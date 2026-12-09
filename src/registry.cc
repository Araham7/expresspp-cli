#include "registry.hpp"

#include <algorithm>
#include <cstdlib>
#include <glob.h>

#include "json.hpp"
#include "util.hpp"

namespace cli {

std::string defaultOwner() {
    const char *o = std::getenv("EXPRESSPP_GITHUB");
    return o && *o ? o : "Araham7";
}

std::string gitUrl(const std::string &repo) {
    // EXPRESSPP_GIT_BASE: a mirror / fork / private server, e.g. https://gitlab.com/me or file:///srv/git
    const char *base = std::getenv("EXPRESSPP_GIT_BASE");
    std::string b = base && *base ? base : "https://github.com/" + defaultOwner();
    while (!b.empty() && b.back() == '/') b.pop_back();
    return b + "/" + repo + ".git";
}
static std::string gh(const std::string &repo) { return gitUrl(repo); }

static std::map<std::string, PkgInfo> builtin() {
    std::map<std::string, PkgInfo> r;
    auto add = [&](PkgInfo p) { r[p.name] = std::move(p); };

    PkgInfo mongo;
    mongo.name = "mongo-cxx-driver";
    mongo.description = "MongoDB C++ driver (needed by nevla)";
    mongo.kind = "tarball";
    mongo.cmakePackage = "mongocxx";
    mongo.tarballVersion = "3.10.2";
    mongo.tarballUrl = "https://github.com/mongodb/mongo-cxx-driver/releases/download/r{version}/mongo-cxx-driver-r{version}.tar.gz";
    mongo.cmakeArgs = {"-DBUILD_SHARED_LIBS=ON", "-DENABLE_TESTS=OFF", "-DCMAKE_CXX_STANDARD=20", "-DBUILD_VERSION={version}"};
    mongo.systemGlobs = {"/usr/local/lib/cmake/mongocxx-*", "/usr/lib/cmake/mongocxx-*", "/usr/lib/*/cmake/mongocxx-*",
                         "/usr/local/lib/cmake/mongocxx", "/usr/lib/*/cmake/mongocxx"};
    mongo.hidden = true;
    add(mongo);

    PkgInfo nevla;
    nevla.name = "nevla";
    nevla.node = "mongoose";
    nevla.description = "Mongoose-style MongoDB ODM: schemas, validation, hooks, populate, co_await";
    nevla.repo = gh("nevla");
    nevla.cmakePackage = "nevla";
    nevla.targets = {"nevla::nevla"};
    nevla.deps = {{"mongo-cxx-driver", "*"}};
    nevla.cmakeArgs = {"-DNEVLA_BUILD_TESTS=OFF", "-DNEVLA_BUILD_EXAMPLES=OFF"};
    add(nevla);

    PkgInfo ex;
    ex.name = "expresspp";
    ex.node = "express";
    ex.description = "Express.js for C++20 on Drogon (+ dotenv, morgan, cors, helmet, jwt, bcrypt, multer, ...)";
    ex.repo = gh("expresspp");
    ex.cmakePackage = "expresspp";
    ex.targets = {"expresspp::expresspp"};
    ex.withOptional = {{"nevla", {"expresspp::nevla"}}};
    ex.cmakeArgs = {"-DEXPRESSPP_BUILD_TESTS=OFF", "-DEXPRESSPP_BUILD_EXAMPLES=OFF"};
    add(ex);

    auto simple = [&](const std::string &name, const std::string &node, const std::string &desc, const std::string &prefix) {
        PkgInfo p;
        p.name = name;
        p.node = node;
        p.description = desc;
        p.repo = gh(name);
        p.cmakePackage = name;
        p.targets = {name + "::" + name};
        p.cmakeArgs = {"-D" + prefix + "_BUILD_TESTS=OFF", "-D" + prefix + "_BUILD_EXAMPLES=OFF"};
        add(p);
    };
    simple("axiospp", "axios", "axios-style HTTP client", "AXIOSPP");
    simple("nodemailerpp", "nodemailer", "Nodemailer-style email (SMTP, attachments)", "NODEMAILERPP");
    simple("socketiopp", "socket.io", "Socket.IO v5 server", "SOCKETIOPP");
    simple("bullmqpp", "bullmq", "BullMQ-style Redis job queue", "BULLMQPP");

    PkgInfo tg;
    tg.name = "cpp-telegram-bot-api";
    tg.node = "node-telegram-bot-api";
    tg.description = "Telegram Bot API (polling, webhooks, keyboards, files)";
    tg.repo = gh("cpp-telegram-bot-api");
    tg.cmakePackage = "cpp-telegram-bot-api";
    tg.targets = {"cpp-telegram-bot-api::cpp-telegram-bot-api"};
    tg.deps = {{"axiospp", "^0.2.0"}};
    tg.cmakeArgs = {"-DTGBOT_BUILD_TESTS=OFF", "-DTGBOT_BUILD_EXAMPLES=OFF"};
    add(tg);

    PkgInfo mon;
    mon.name = "nodemonpp";
    mon.node = "nodemon";
    mon.description = "Rebuild + restart on every save (dev tool)";
    mon.kind = "tool";
    mon.repo = gh("nodemonpp");
    mon.bin = "nodemonpp";
    mon.cmakeArgs = {"-DNODEMONPP_BUILD_TESTS=OFF"};
    add(mon);
    return r;
}

static std::vector<std::string> strings(const Json &a) {
    std::vector<std::string> out;
    for (auto &x : a.arr()) out.push_back(x.str());
    return out;
}

// ~/.config/expresspp/registry.json: {"mypkg": {"repo": "...", "cmakePackage": "...", "targets": [...], ...}}
static void overlay(std::map<std::string, PkgInfo> &r) {
    fs::path f = homeDir() / ".config" / "expresspp" / "registry.json";
    if (const char *e = std::getenv("EXPRESSPP_REGISTRY")) f = e;
    if (!fs::exists(f)) return;
    Json j = Json::parse(readFile(f));
    for (auto &[name, v] : j.obj()) {
        PkgInfo &p = r[name];
        p.name = name;
        if (v.has("description")) p.description = v["description"].str();
        if (v.has("kind")) p.kind = v["kind"].str();
        if (v.has("repo")) p.repo = v["repo"].str();
        if (v.has("cmakePackage")) p.cmakePackage = v["cmakePackage"].str();
        if (v.has("targets")) p.targets = strings(v["targets"]);
        if (v.has("cmakeArgs")) p.cmakeArgs = strings(v["cmakeArgs"]);
        if (v.has("bin")) p.bin = v["bin"].str();
        if (v.has("node")) p.node = v["node"].str();
        if (v.has("deps"))
            for (auto &[d, range] : v["deps"].obj()) p.deps[d] = range.str();
    }
}

const std::map<std::string, PkgInfo> &registry() {
    static std::map<std::string, PkgInfo> r = [] {
        auto m = builtin();
        overlay(m);
        return m;
    }();
    return r;
}

static size_t distance(const std::string &a, const std::string &b) {
    std::vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) prev[j] = j;
    for (size_t i = 1; i <= a.size(); i++) {
        cur[0] = i;
        for (size_t j = 1; j <= b.size(); j++)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + static_cast<size_t>(a[i - 1] != b[j - 1])});
        prev = cur;
    }
    return prev[b.size()];
}

const PkgInfo &pkg(const std::string &name) {
    const auto &r = registry();
    auto it = r.find(name);
    if (it != r.end()) return it->second;
    // npm names -> ours ("express" -> expresspp)
    for (auto &[n, p] : r)
        if (p.node == name) throw Fatal("unknown package '" + name + "'. The C++ version of " + name + " is '" + n + "'");
    std::string best;
    size_t bestD = 99;
    for (auto &[n, p] : r)
        if (!p.hidden && distance(name, n) < bestD) bestD = distance(name, n), best = n;
    throw Fatal("unknown package '" + name + "'" + (bestD <= 3 ? ". Did you mean '" + best + "'?" : "") +
                " (see: expresspp search)");
}

}  // namespace cli
