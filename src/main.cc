// expresspp: npm for the Express++ / Drogon C++ ecosystem.
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>

#include "json.hpp"
#include "project.hpp"
#include "registry.hpp"
#include "semver.hpp"
#include "templates.hpp"
#include "util.hpp"

using namespace cli;

static const char *VERSION = "0.1.0";

static const char *HELP = R"(expresspp: npm for C++ (Express++ / Drogon)

Usage: expresspp <command> [options]

Project
  init [name] [--template minimal|starter] [--no-install] [--no-git]
                         new project (like npm init / npx create-...)
  install, i             install everything in expresspp.json, write expresspp-lock.json
  ci                     install exactly what expresspp-lock.json says (CI / production)
  add <pkg[@range]>...   add packages (--dev for devDependencies), e.g. add axiospp nevla@^0.5
  remove, rm <pkg>...    remove packages
  update [pkg...]        newest versions allowed by expresspp.json, rewrites the lock file
  outdated               current / wanted / latest of every package
  list, ls               installed package tree

Scripts (from "scripts" in expresspp.json)
  run <script> [args]    run a script
  build | start | test   shortcuts for run build / start / test
  dev                    nodemonpp: rebuild + restart on every save

Packages
  search [text]          available packages (and the npm package each one mirrors)
  info <pkg>             description, versions, dependencies

Machine
  doctor                 check compiler, cmake, git and system libraries
  setup [--yes]          install the system libraries with apt (Ubuntu / Debian)
  cache path|ls|clean    the build cache (~/.cache/expresspp)

Options: -v / --verbose   -j N (parallel build jobs)   --version   --help
Env:     EXPRESSPP_HOME (cache folder)   EXPRESSPP_GITHUB (GitHub owner of the packages, default Araham7)
         EXPRESSPP_GIT_BASE (another git server / mirror)   EXPRESSPP_JOBS (build jobs)
)";

/* ---------------------------------------------------------------- helpers */
static Project openProject() {
    auto dir = Project::find(fs::current_path());
    if (!dir) throw Fatal("no expresspp.json here or in a parent folder. Start one with: expresspp init");
    return Project(*dir);
}

static void installProject(Project &p, Project::Options o, bool writeLock = true) {
    if (p.ensureCMakeHook()) ok("CMakeLists.txt: added include(.expresspp/deps.cmake)");
    auto direct = p.direct();
    if (direct.empty()) {
        p.writeCMake({});
        if (writeLock) p.writeLock({});
        info(dim("no packages in expresspp.json yet (expresspp add <pkg>)"));
        return;
    }
    info(bold("Resolving") + dim(" (" + std::to_string(direct.size()) + " direct packages)"));
    auto pkgs = p.resolve(o);
    p.build(pkgs);
    if (writeLock) p.writeLock(pkgs);
    p.writeCMake(pkgs);
    std::cout << std::endl;
    for (auto &r : pkgs)
        if (r.direct) std::cout << "  " << green("+") << " " << r.name << " " << bold(r.version) << (r.dev ? dim(" (dev)") : "") << "\n";
    size_t indirect = std::count_if(pkgs.begin(), pkgs.end(), [](auto &r) { return !r.direct; });
    if (indirect) std::cout << dim("  + " + std::to_string(indirect) + " dependencies of those") << "\n";
    std::cout << std::endl;
    ok(std::string("installed. ") + (writeLock ? "expresspp-lock.json updated. " : "") + "Link your program to " + cyan("expresspp_deps") +
       " (already done in projects made by expresspp init).");
}

static std::pair<std::string, std::string> splitSpec(const std::string &spec) {
    auto at = spec.rfind('@');
    if (at == std::string::npos || at == 0) return {spec, ""};
    return {spec.substr(0, at), spec.substr(at + 1)};
}

static std::string latestOf(const std::string &name) {
    const auto &pub = published(name);
    std::optional<Version> best;
    for (auto &v : pub.versions)
        if (v.pre.empty() && (!best || *best < v)) best = v;
    if (!best) throw Fatal(name + " has no published versions yet");
    return best->str();
}

static std::string sanitizeName(std::string n) {
    for (auto &c : n)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') c = '-';
    return n;
}

/* ---------------------------------------------------------------- commands */
static int cmdInit(std::vector<std::string> args) {
    std::string name, tmpl = "minimal";
    bool install = true, git = true;
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == "--template" || args[i] == "-t") {
            if (i + 1 >= args.size()) throw Fatal("--template needs a name: minimal | starter");
            tmpl = args[++i];
        } else if (args[i].rfind("--template=", 0) == 0) tmpl = args[i].substr(11);
        else if (args[i] == "--no-install") install = false;
        else if (args[i] == "--no-git") git = false;
        else if (args[i] == "-y" || args[i] == "--yes") {
        } else if (name.empty()) name = args[i];
        else throw Fatal("unexpected argument: " + args[i]);
    }
    fs::path dir = name.empty() || name == "." ? fs::current_path() : fs::absolute(name);
    if (name.empty() || name == ".") name = dir.filename().string();
    name = sanitizeName(name);
    if (fs::exists(dir / "expresspp.json")) throw Fatal(dir.string() + " already has an expresspp.json");
    if (fs::exists(dir) && !fs::is_empty(dir) && dir != fs::current_path())
        throw Fatal(dir.string() + " exists and is not empty");
    fs::create_directories(dir);

    auto put = [&](const std::string &file, std::string text) {
        for (size_t at; (at = text.find("{{name}}")) != std::string::npos;) text.replace(at, 8, name);
        std::string cname = name;
        std::replace(cname.begin(), cname.end(), '-', '_');
        for (size_t at; (at = text.find("{{cname}}")) != std::string::npos;) text.replace(at, 9, cname);
        if (!fs::exists(dir / file)) writeFile(dir / file, text);
    };

    if (tmpl == "minimal") {
        put("expresspp.json", templates::manifest);
        put("CMakeLists.txt", templates::cmake);
        put("src/main.cc", templates::mainCc);
        put(".env.example", templates::env);
        put(".env", templates::env);
        put(".gitignore", templates::gitignore);
        put("README.md", templates::readme);
        Project p(dir);
        p.manifest["dependencies"]["expresspp"] = "^" + latestOf("expresspp");
        p.manifest["devDependencies"]["nodemonpp"] = "^" + latestOf("nodemonpp");
        p.save();
    } else if (tmpl == "starter") {
        std::string url = gitUrl("expresspp-starter");
        auto tags = run({"git", "ls-remote", "--tags", url}, "", true);
        if (tags.code != 0) throw Fatal("cannot reach " + url);
        std::optional<Version> best;
        std::stringstream ss(tags.out);
        std::string line;
        while (std::getline(ss, line)) {
            auto pos = line.find("refs/tags/");
            if (pos == std::string::npos || line.find("^{}") != std::string::npos) continue;
            if (auto v = Version::parse(line.substr(pos + 10)); v && (!best || *best < *v)) best = v;
        }
        fs::path tmp = cacheRoot() / "tmp" / ("starter-" + std::to_string(getpid()));
        fs::remove_all(tmp);
        std::vector<std::string> clone = {"git", "-c", "advice.detachedHead=false", "clone", "--quiet", "--depth", "1"};
        if (best) clone.insert(clone.end(), {"--branch", "v" + best->str()});
        clone.insert(clone.end(), {url, tmp.string()});
        if (run(clone).code != 0) throw Fatal("could not download the starter template");
        fs::remove_all(tmp / ".git");
        for (auto &e : fs::directory_iterator(tmp)) fs::rename(e.path(), dir / e.path().filename());
        fs::remove_all(tmp);
        Project p(dir);
        p.manifest["name"] = name;
        p.manifest["version"] = "0.1.0";
        p.save();
        if (!fs::exists(dir / ".env") && fs::exists(dir / ".env.example")) fs::copy_file(dir / ".env.example", dir / ".env");
        std::string gi = fs::exists(dir / ".gitignore") ? readFile(dir / ".gitignore") : "";
        if (gi.find(".expresspp/") == std::string::npos) writeFile(dir / ".gitignore", gi + ".expresspp/\n");
        ok("starter template" + (best ? " v" + best->str() : std::string()));
    } else {
        throw Fatal("unknown template '" + tmpl + "' (minimal | starter)");
    }
    ok("created " + bold(name) + " in " + dir.string());

    if (git && which("git") && !fs::exists(dir / ".git")) run({"git", "init", "-q", "-b", "main"}, dir.string());
    if (install) {
        fs::current_path(dir);
        Project p(dir);
        installProject(p, {});
    }
    std::cout << "\nNext:\n";
    if (dir != fs::current_path()) std::cout << "  cd " << fs::relative(dir) .string() << "\n";
    if (!install) std::cout << "  expresspp install\n";
    std::cout << "  expresspp dev        " << dim("# build, run, restart on save") << "\n";
    return 0;
}

static int cmdInstall(bool ci, bool production) {
    Project p = openProject();
    Project::Options o;
    if (ci) {
        if (p.lock.isNull()) throw Fatal("expresspp ci needs expresspp-lock.json (run expresspp install once and commit it)");
        o.frozen = true;
    }
    o.production = production;
    installProject(p, o, !ci);
    return 0;
}

static int cmdAdd(const std::vector<std::string> &args) {
    bool dev = false;
    std::vector<std::string> specs;
    for (auto &a : args) {
        if (a == "--dev" || a == "-D" || a == "--save-dev") dev = true;
        else specs.push_back(a);
    }
    if (specs.empty()) throw Fatal("which package? e.g. expresspp add axiospp");
    Project p = openProject();
    for (auto &spec : specs) {
        auto [name, range] = splitSpec(spec);
        const PkgInfo &info = pkg(name);
        if (info.hidden) throw Fatal(name + " is installed automatically when needed");
        if (range.empty()) range = "^" + latestOf(name);
        try {
            Range::parse(range);
        } catch (const std::exception &) {
            throw Fatal("bad version range: " + range);
        }
        bool asDev = dev || info.kind == "tool";
        const char *section = asDev ? "devDependencies" : "dependencies";
        const char *other = asDev ? "dependencies" : "devDependencies";
        if (p.manifest.has(other)) p.manifest[other].erase(name);
        p.manifest[section][name] = range;
        ok("added " + name + "@" + range + dim(asDev ? " (dev)" : ""));
    }
    std::string before = fs::exists(p.manifestPath()) ? readFile(p.manifestPath()) : "";
    p.save();
    try {
        installProject(p, {});
    } catch (...) {
        writeFile(p.manifestPath(), before);  // don't leave a range that cannot be installed
        warn("expresspp.json was not changed");
        throw;
    }
    return 0;
}

static int cmdRemove(const std::vector<std::string> &names) {
    if (names.empty()) throw Fatal("which package? e.g. expresspp remove axiospp");
    Project p = openProject();
    for (auto &n : names) {
        bool a = p.manifest.has("dependencies") && p.manifest["dependencies"].erase(n);
        bool b = p.manifest.has("devDependencies") && p.manifest["devDependencies"].erase(n);
        if (!a && !b) warn(n + " is not in expresspp.json");
        else ok("removed " + n);
    }
    p.save();
    installProject(p, {});
    return 0;
}

static int cmdUpdate(const std::vector<std::string> &names) {
    Project p = openProject();
    std::map<std::string, std::string> before;
    for (auto &[k, v] : p.lock["packages"].obj()) before[k] = v["version"].str();
    Project::Options o;
    if (names.empty()) o.useLock = false;
    for (auto &n : names) {
        pkg(n);
        o.refresh.insert(n);
    }
    installProject(p, o);
    bool changed = false;
    for (auto &[k, v] : p.lock["packages"].obj()) {
        std::string now = v["version"].str();
        if (before.count(k) && before[k] != now) {
            std::cout << "  " << k << " " << dim(before[k]) << " → " << green(now) << "\n";
            changed = true;
        }
    }
    if (!changed) info(dim("everything was already the newest allowed version"));
    return 0;
}

static int cmdOutdated() {
    Project p = openProject();
    std::cout << bold("Package") << std::string(22, ' ') << bold("Current") << "   " << bold("Wanted") << "    " << bold("Latest") << "\n";
    int n = 0;
    for (auto &[name, rangeText] : p.direct()) {
        Range range = Range::parse(rangeText);
        std::string current = p.lock["packages"][name]["version"].str("-");
        const auto &pub = published(name);
        auto wanted = range.best(pub.versions);
        std::optional<Version> latest;
        for (auto &v : pub.versions)
            if (v.pre.empty() && (!latest || *latest < v)) latest = v;
        std::string w = wanted ? wanted->str() : "-", l = latest ? latest->str() : "-";
        bool behind = current != l;
        n += behind;
        auto pad = [](std::string s, size_t width) { return s + std::string(width > s.size() ? width - s.size() : 1, ' '); };
        std::cout << pad(name, 29) << pad(current, 10) << pad(w, 10) << (behind ? yellow(l) : l) << "\n";
    }
    std::cout << dim(n ? "\n`expresspp update` moves to Wanted; for Latest change the range in expresspp.json (or expresspp add pkg@latest)"
                       : "\neverything is up to date")
              << "\n";
    return 0;
}

static int cmdList() {
    Project p = openProject();
    const Json &pk = p.lock["packages"];
    if (!pk.isObject()) throw Fatal("nothing installed yet (expresspp install)");
    std::cout << bold(p.manifest["name"].str("app")) << "@" << p.manifest["version"].str("0.0.0") << "\n";
    auto directs = p.direct();
    std::vector<std::string> names;
    for (auto &[k, r] : directs) names.push_back(k);
    std::function<void(const std::string &, const std::string &, bool)> show = [&](const std::string &n, const std::string &indent, bool last) {
        const Json &e = pk[n];
        std::cout << indent << (last ? "└── " : "├── ") << n << " " << green(e["version"].str("?")) << (e["dev"].boolean() ? dim(" dev") : "") << "\n";
        std::vector<std::string> kids;
        for (auto &[d, v] : e["dependencies"].obj()) kids.push_back(d);
        for (size_t i = 0; i < kids.size(); i++) show(kids[i], indent + (last ? "    " : "│   "), i + 1 == kids.size());
    };
    for (size_t i = 0; i < names.size(); i++) show(names[i], "", i + 1 == names.size());
    return 0;
}

static int cmdRun(const std::string &script, const std::vector<std::string> &extra) {
    Project p = openProject();
    const Json &scripts = p.manifest["scripts"];
    if (!scripts.has(script)) {
        std::string list;
        for (auto &[k, v] : scripts.obj()) list += "\n  " + k + ": " + v.str();
        throw Fatal("no script \"" + script + "\" in expresspp.json" + (list.empty() ? "" : ". Scripts:" + list));
    }
    std::string cmd = scripts[script].str();
    for (auto &a : extra) cmd += " '" + std::regex_replace(a, std::regex("'"), "'\\''") + "'";
    info(dim("> " + cmd));
    return shell(cmd, p.dir.string());
}

static int cmdBuiltin(const std::string &what, const std::vector<std::string> &extra) {
    Project p = openProject();
    if (p.manifest["scripts"].has(what)) return cmdRun(what, extra);
    if (what == "build") {
        if (shell("cmake -S . -B build", p.dir.string()) != 0) return 1;
        return shell("cmake --build build -j", p.dir.string());
    }
    if (what == "start") return shell("./build/server", p.dir.string());
    if (what == "test") return shell("ctest --test-dir build --output-on-failure", p.dir.string());
    return 1;
}

static int cmdDev(const std::vector<std::string> &extra) {
    Project p = openProject();
    if (p.manifest["scripts"].has("dev")) return cmdRun("dev", extra);
    fs::path local = p.dir / ".expresspp" / "bin" / "nodemonpp";
    std::string prog = fs::exists(local) ? local.string() : (which("nodemonpp") ? "nodemonpp" : "");
    if (prog.empty()) throw Fatal("nodemonpp is not installed: expresspp add nodemonpp");
    std::vector<std::string> argv = {prog};
    argv.insert(argv.end(), extra.begin(), extra.end());
    std::cout.flush();
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    if (chdir(p.dir.c_str()) != 0) throw Fatal("cannot enter " + p.dir.string());
    execvp(a[0], a.data());  // replace ourselves: Ctrl+C goes straight to nodemonpp
    throw Fatal("could not start " + prog);
}

static int cmdSearch(const std::string &text) {
    for (auto &[name, p] : registry()) {
        if (p.hidden) continue;
        std::string hay = name + " " + p.node + " " + p.description;
        std::string t = text, h = hay;
        std::transform(t.begin(), t.end(), t.begin(), ::tolower);
        std::transform(h.begin(), h.end(), h.begin(), ::tolower);
        if (!text.empty() && h.find(t) == std::string::npos) continue;
        std::string pad(name.size() < 24 ? 24 - name.size() : 1, ' ');
        std::cout << bold(name) << pad << (p.node.empty() ? "" : dim("(npm: " + p.node + ") ")) << p.description << "\n";
    }
    return 0;
}

static int cmdInfo(const std::string &name) {
    const PkgInfo &p = pkg(name);
    std::cout << bold(p.name) << (p.node.empty() ? "" : dim("  ≈ npm " + p.node)) << "\n" << p.description << "\n\n";
    if (!p.repo.empty()) std::cout << "repo:     " << p.repo << "\n";
    if (!p.cmakePackage.empty()) std::cout << "cmake:    find_package(" << p.cmakePackage << ")\n";
    if (!p.targets.empty()) {
        std::cout << "link:     ";
        for (auto &t : p.targets) std::cout << t << " ";
        std::cout << dim("(automatic through expresspp_deps)") << "\n";
    }
    if (!p.deps.empty()) {
        std::cout << "needs:    ";
        for (auto &[d, r] : p.deps) std::cout << d << "@" << r << " ";
        std::cout << "\n";
    }
    const auto &pub = published(name);
    std::cout << "versions: ";
    for (auto it = pub.versions.rbegin(); it != pub.versions.rend(); ++it) std::cout << it->str() << " ";
    std::cout << "\n\nexpresspp add " << name << "\n";
    return 0;
}

/* ---- doctor / setup ---- */
struct Check {
    std::string what;
    bool ok;
    std::string detail, apt;
};

static int versionOf(const std::string &out, int *minor = nullptr) {
    std::smatch m;
    if (std::regex_search(out, m, std::regex(R"((\d+)\.(\d+)(\.\d+)?)"))) {
        if (minor) *minor = std::stoi(m[2]);
        return std::stoi(m[1]);
    }
    return 0;
}

static bool anyExists(std::initializer_list<const char *> paths) {
    for (auto *p : paths)
        if (fs::exists(p)) return true;
    return false;
}

static bool pkgConfig(const std::string &name) { return which("pkg-config") && run({"pkg-config", "--exists", name}, "", true).code == 0; }

static std::vector<Check> checks() {
    std::vector<Check> c;
    std::string cxx = std::getenv("CXX") ? std::getenv("CXX") : "g++";
    if (which(cxx)) {
        auto out = run({cxx, "--version"}, "", true).out;
        int v = versionOf(out);
        bool clang = out.find("clang") != std::string::npos;
        bool good = clang ? v >= 15 : v >= 12;
        c.push_back({"C++20 compiler (" + cxx + ")", good, out.substr(0, out.find('\n')) + (good ? "" : "  → need GCC 12+ (13 recommended) or Clang 15+"), "g++"});
    } else {
        c.push_back({"C++ compiler", false, "g++ not found", "build-essential"});
    }
    if (which("cmake")) {
        int minor = 0, major = versionOf(run({"cmake", "--version"}, "", true).out, &minor);
        bool good = major > 3 || (major == 3 && minor >= 16);
        c.push_back({"cmake", good, std::to_string(major) + "." + std::to_string(minor) + (good ? "" : "  → need 3.16+"), "cmake"});
    } else {
        c.push_back({"cmake", false, "not found", "cmake"});
    }
    c.push_back({"git", which("git"), which("git") ? "" : "not found", "git"});
    c.push_back({"curl or wget", which("curl") || which("wget"), "", "curl"});
    c.push_back({"pkg-config", which("pkg-config"), "", "pkg-config"});
    c.push_back({"Drogon", anyExists({"/usr/lib/x86_64-linux-gnu/cmake/Drogon", "/usr/lib/aarch64-linux-gnu/cmake/Drogon",
                                      "/usr/local/lib/cmake/Drogon", "/usr/lib/cmake/Drogon"}),
                 "web framework under everything", "libdrogon-dev libtrantor-dev libjsoncpp-dev uuid-dev zlib1g-dev libbrotli-dev libc-ares-dev "
                                                   "libpq-dev libmariadb-dev libsqlite3-dev libhiredis-dev libyaml-cpp-dev"});
    c.push_back({"OpenSSL", anyExists({"/usr/include/openssl/evp.h", "/usr/local/include/openssl/evp.h"}), "jwt, crypto, TLS", "libssl-dev"});
    c.push_back({"libsodium", pkgConfig("libsodium"), "argon2 (express::hash)", "libsodium-dev"});
    c.push_back({"libxcrypt", pkgConfig("libxcrypt"), "bcrypt (express::hash)", "libcrypt-dev"});
    c.push_back({"libcurl", pkgConfig("libcurl"), "nodemailerpp (SMTP)", "libcurl4-openssl-dev"});
    c.push_back({"hiredis", pkgConfig("hiredis"), "bullmqpp (Redis)", "libhiredis-dev"});
    c.push_back({"libmongoc", pkgConfig("libmongoc-1.0"), "nevla (MongoDB)", "libmongoc-dev libbson-dev"});
    return c;
}

static int cmdDoctor() {
    std::cout << bold("expresspp doctor") << dim("  (v" + std::string(VERSION) + ")") << "\n\n";
    std::set<std::string> missing;
    int bad = 0;
    for (auto &c : checks()) {
        std::cout << (c.ok ? green("  ✔ ") : red("  ✘ ")) << c.what << (c.detail.empty() ? "" : dim("  " + c.detail)) << "\n";
        if (!c.ok) {
            bad++;
            missing.insert(c.apt);
        }
    }
    std::cout << "\n  cache: " << cacheRoot().string() << "\n";
    if (auto dir = Project::find(fs::current_path())) {
        Project p(*dir);
        bool locked = !p.lock.isNull();
        std::cout << "  project: " << p.manifest["name"].str("?") << (locked ? "" : yellow("  (no expresspp-lock.json yet: expresspp install)")) << "\n";
        if (locked) {
            try {
                Project::Options o;
                o.frozen = true;
                p.resolve(o);
                std::cout << green("  ✔ ") << "expresspp-lock.json matches expresspp.json\n";
            } catch (const Fatal &e) {
                std::cout << red("  ✘ ") << e.what() << "\n";
                bad++;
            }
        }
    }
    if (!missing.empty()) {
        std::string list;
        for (auto &m : missing) list += " " + m;
        std::cout << "\nFix (Ubuntu / Debian):  " << cyan("expresspp setup") << "\n" << dim("  = sudo apt-get install -y" + list) << "\n";
    } else {
        std::cout << "\n" << green("All good.") << "\n";
    }
    return bad ? 1 : 0;
}

static int cmdSetup(bool yes) {
    std::set<std::string> pkgs = {"build-essential", "cmake", "git", "curl", "pkg-config"};
    for (auto &c : checks())
        if (!c.ok) {
            std::stringstream ss(c.apt);
            std::string w;
            while (ss >> w) pkgs.insert(w);
        }
    std::string cmd = std::string(geteuid() == 0 ? "" : "sudo ") + "apt-get install -y";
    for (auto &p : pkgs) cmd += " " + p;
    std::cout << "Will run:\n  " << cyan(cmd) << "\n";
    if (!which("apt-get")) throw Fatal("apt-get not found: install these with your system's package manager");
    if (!yes) {
        std::cout << "Continue? [y/N] " << std::flush;
        std::string a;
        std::getline(std::cin, a);
        if (a != "y" && a != "Y" && a != "yes") return 1;
    }
    std::string update = std::string(geteuid() == 0 ? "" : "sudo ") + "apt-get update";
    if (shell(update, "") != 0) return 1;
    return shell(cmd, "");
}

static int cmdCache(const std::vector<std::string> &args) {
    std::string sub = args.empty() ? "ls" : args[0];
    if (sub == "path") {
        std::cout << cacheRoot().string() << "\n";
    } else if (sub == "ls") {
        if (!fs::exists(storeDir())) {
            info(dim("cache is empty"));
            return 0;
        }
        std::vector<std::string> entries;
        for (auto &e : fs::directory_iterator(storeDir())) entries.push_back(e.path().filename().string());
        std::sort(entries.begin(), entries.end());
        for (auto &e : entries) std::cout << "  " << e << "\n";
        std::cout << dim(std::to_string(entries.size()) + " builds in " + storeDir().string()) << "\n";
    } else if (sub == "clean") {
        std::uintmax_t n = fs::exists(cacheRoot()) ? fs::remove_all(cacheRoot()) : 0;
        ok("removed " + std::to_string(n) + " files from " + cacheRoot().string() +
           " (projects need `expresspp install` again)");
    } else {
        throw Fatal("expresspp cache path | ls | clean");
    }
    return 0;
}

/* ---------------------------------------------------------------- main */
int main(int argc, char **argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "-v" || a == "--verbose") gVerbose = true;
        else if (a == "--no-color") gColor = false;
        else if (a == "-j" && i + 1 < argc) setenv("EXPRESSPP_JOBS", argv[++i], 1);
        else if (a.rfind("-j", 0) == 0 && a.size() > 2 && std::isdigit(static_cast<unsigned char>(a[2])))
            setenv("EXPRESSPP_JOBS", a.c_str() + 2, 1);
        else args.push_back(a);
    }
    if (args.empty() || args[0] == "help" || args[0] == "--help" || args[0] == "-h") {
        std::cout << HELP;
        return 0;
    }
    if (args[0] == "--version" || args[0] == "version") {
        std::cout << VERSION << "\n";
        return 0;
    }
    std::string cmd = args[0];
    std::vector<std::string> rest(args.begin() + 1, args.end());
    try {
        if (cmd == "init" || cmd == "create" || cmd == "new") return cmdInit(rest);
        if (cmd == "install" || cmd == "i") {
            if (!rest.empty() && rest[0][0] != '-') return cmdAdd(rest);  // `expresspp install axiospp` = add, like npm
            bool prod = std::find(rest.begin(), rest.end(), "--production") != rest.end();
            return cmdInstall(false, prod);
        }
        if (cmd == "ci") return cmdInstall(true, std::find(rest.begin(), rest.end(), "--production") != rest.end());
        if (cmd == "add") return cmdAdd(rest);
        if (cmd == "remove" || cmd == "rm" || cmd == "uninstall") return cmdRemove(rest);
        if (cmd == "update" || cmd == "upgrade" || cmd == "up") return cmdUpdate(rest);
        if (cmd == "outdated") return cmdOutdated();
        if (cmd == "list" || cmd == "ls") return cmdList();
        if (cmd == "run") {
            if (rest.empty()) return cmdRun("", {});
            return cmdRun(rest[0], std::vector<std::string>(rest.begin() + 1, rest.end()));
        }
        if (cmd == "build" || cmd == "start" || cmd == "test") return cmdBuiltin(cmd, rest);
        if (cmd == "dev") return cmdDev(rest);
        if (cmd == "search") return cmdSearch(rest.empty() ? "" : rest[0]);
        if (cmd == "info" || cmd == "view" || cmd == "show") {
            if (rest.empty()) throw Fatal("expresspp info <package>");
            return cmdInfo(rest[0]);
        }
        if (cmd == "doctor") return cmdDoctor();
        if (cmd == "setup") return cmdSetup(std::find(rest.begin(), rest.end(), "--yes") != rest.end() ||
                                            std::find(rest.begin(), rest.end(), "-y") != rest.end());
        if (cmd == "cache") return cmdCache(rest);
        // `expresspp <script>` runs a script, like `npm run` shortcuts in some tools
        if (auto dir = Project::find(fs::current_path())) {
            Project p(*dir);
            if (p.manifest["scripts"].has(cmd)) return cmdRun(cmd, rest);
        }
        throw Fatal("unknown command '" + cmd + "' (expresspp --help)");
    } catch (const Fatal &e) {
        std::cerr << red("✘ ") << e.what() << std::endl;
        return 1;
    } catch (const std::exception &e) {
        std::cerr << red("✘ ") << e.what() << std::endl;
        return 1;
    }
}
