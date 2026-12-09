#include "project.hpp"

#include <glob.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <deque>
#include <functional>
#include <iostream>
#include <regex>
#include <sstream>

#include "registry.hpp"

namespace cli {

/* ---------------------------------------------------------------- project files */
Project::Project(fs::path d) : dir(std::move(d)) {
    if (!fs::exists(manifestPath())) throw Fatal("no expresspp.json in " + dir.string() + " (run: expresspp init)");
    manifest = Json::parse(readFile(manifestPath()));
    if (fs::exists(lockPath())) lock = Json::parse(readFile(lockPath()));
}

std::optional<fs::path> Project::find(fs::path from) {
    from = fs::absolute(from);
    while (true) {
        if (fs::exists(from / "expresspp.json")) return from;
        if (!from.has_parent_path() || from.parent_path() == from) return std::nullopt;
        from = from.parent_path();
    }
}

void Project::save() const { writeFile(manifestPath(), manifest.dump() + "\n"); }

std::map<std::string, std::string> Project::direct(bool *anyDev) const {
    std::map<std::string, std::string> out;
    for (auto &[k, v] : manifest["dependencies"].obj()) out[k] = v.str("*");
    for (auto &[k, v] : manifest["devDependencies"].obj()) {
        out.emplace(k, v.str("*"));
        if (anyDev) *anyDev = true;
    }
    return out;
}

bool Project::isDev(const std::string &name) const {
    return manifest["devDependencies"].has(name) && !manifest["dependencies"].has(name);
}

/* ---------------------------------------------------------------- published versions */
const Published &published(const std::string &name) {
    static std::map<std::string, Published> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    const PkgInfo &p = pkg(name);
    Published pub;
    if (p.kind == "tarball") {
        pub.versions.push_back(*Version::parse(p.tarballVersion));
    } else {
        auto r = run({"git", "ls-remote", "--tags", p.repo}, "", true);
        if (r.code != 0) throw Fatal("cannot reach " + p.repo + " (internet? git installed?)\n" + r.out);
        std::stringstream ss(r.out);
        std::string line;
        std::map<std::string, std::string> tagSha, peeled;
        while (std::getline(ss, line)) {
            auto tab = line.find('\t');
            if (tab == std::string::npos) continue;
            std::string sha = line.substr(0, tab), ref = line.substr(tab + 1);
            if (ref.rfind("refs/tags/", 0) != 0) continue;
            ref = ref.substr(10);
            bool isPeeled = ref.size() > 3 && ref.compare(ref.size() - 3, 3, "^{}") == 0;
            if (isPeeled) ref = ref.substr(0, ref.size() - 3);
            auto v = Version::parse(ref);
            if (!v) continue;
            (isPeeled ? peeled : tagSha)[v->str()] = sha;
        }
        for (auto &[ver, sha] : tagSha) {
            pub.versions.push_back(*Version::parse(ver));
            pub.commits[ver] = peeled.count(ver) ? peeled[ver] : sha;  // annotated tags: the commit, not the tag object
        }
        std::sort(pub.versions.begin(), pub.versions.end());
    }
    return cache.emplace(name, std::move(pub)).first->second;
}

static bool systemHas(const PkgInfo &p) {
    if (const char *e = std::getenv("EXPRESSPP_NO_SYSTEM"); e && *e && *e != '0') return false;  // always build (hermetic)
    for (const auto &pattern : p.systemGlobs) {
        glob_t g{};
        bool found = glob(pattern.c_str(), 0, nullptr, &g) == 0 && g.gl_pathc > 0;
        globfree(&g);
        if (found) return true;
    }
    return false;
}

/* ---------------------------------------------------------------- resolve */
std::vector<Resolved> Project::resolve(const Options &o) {
    struct Want {
        std::string range, from;
    };
    std::map<std::string, std::vector<Want>> wants;
    std::map<std::string, Resolved> chosen;
    std::deque<std::string> queue;

    for (auto &[name, range] : direct()) {
        if (o.production && isDev(name)) continue;
        pkg(name);  // unknown name -> clear error now
        wants[name].push_back({range, "expresspp.json"});
        queue.push_back(name);
    }

    const Json &locked = lock["packages"];
    int guard = 0;
    while (!queue.empty()) {
        if (++guard > 1000) throw Fatal("dependency resolution does not settle (circular ranges?)");
        std::string name = queue.front();
        queue.pop_front();
        const PkgInfo &p = pkg(name);

        std::vector<Range> ranges;
        for (auto &w : wants[name]) {
            try {
                ranges.push_back(Range::parse(w.range));
            } catch (const std::exception &) {
                throw Fatal("bad version range \"" + w.range + "\" for " + name + " (in " + w.from + ")");
            }
        }
        auto fits = [&](const Version &v) {
            for (auto &r : ranges)
                if (!r.matches(v)) return false;
            return true;
        };

        Resolved r;
        r.name = name;
        if (p.kind == "tarball") {
            r.version = p.tarballVersion;
            r.url = p.tarballUrl;
            r.system = systemHas(p);
        } else {
            r.url = p.repo;
            const Json &l = locked[name];
            auto lv = Version::parse(l["version"].str());
            if (o.useLock && !o.refresh.count(name) && lv && fits(*lv)) {
                r.version = lv->str();
                r.commit = l["commit"].str();
            } else if (o.frozen) {
                std::string why = lv ? "locked " + lv->str() + " does not match" : "it is not in the lock file";
                throw Fatal("expresspp-lock.json is out of date for " + name + " (" + why +
                            "). Run `expresspp install` and commit the new lock file.");
            } else {
                const Published &pub = published(name);
                std::optional<Version> best;
                for (auto &v : pub.versions)
                    if (fits(v) && (!best || *best < v)) best = v;
                if (!best) {
                    std::string msg = "no version of " + name + " matches";
                    for (auto &w : wants[name]) msg += "\n    " + w.range + "  (from " + w.from + ")";
                    msg += "\n  published: ";
                    for (auto &v : pub.versions) msg += v.str() + " ";
                    throw Fatal(msg);
                }
                r.version = best->str();
                r.commit = pub.commits.at(best->str());
            }
        }
        auto prev = chosen.find(name);
        if (prev != chosen.end() && prev->second.version == r.version) continue;
        chosen[name] = r;
        for (auto &[dep, range] : p.deps) {
            wants[dep].push_back({range, name + "@" + r.version});
            queue.push_back(dep);
        }
    }

    // dependencies of each package (+ optional ones that are part of this project)
    for (auto &[name, r] : chosen) {
        const PkgInfo &p = pkg(name);
        for (auto &[dep, range] : p.deps) r.deps[dep] = chosen.at(dep).version;
        for (auto &[opt, targets] : p.withOptional)
            if (chosen.count(opt)) r.deps[opt] = chosen.at(opt).version;
    }
    // dev-only = not reachable from a normal dependency
    std::set<std::string> prod;
    std::function<void(const std::string &)> mark = [&](const std::string &n) {
        if (!prod.insert(n).second) return;
        for (auto &[d, v] : chosen.at(n).deps) mark(d);
    };
    auto directs = direct();
    for (auto &[name, range] : directs)
        if (chosen.count(name) && !isDev(name)) mark(name);
    for (auto &[name, r] : chosen) {
        r.dev = !prod.count(name);
        r.direct = directs.count(name) > 0;
    }

    // topological order: dependencies first
    std::vector<Resolved> out;
    std::set<std::string> done, visiting;
    std::function<void(const std::string &)> visit = [&](const std::string &n) {
        if (done.count(n)) return;
        if (!visiting.insert(n).second) throw Fatal("dependency cycle at " + n);
        for (auto &[d, v] : chosen.at(n).deps) visit(d);
        done.insert(n);
        out.push_back(chosen.at(n));
    };
    for (auto &[name, r] : chosen) visit(name);
    for (auto &r : out) r.prefix = r.system ? fs::path() : storeDir() / storeKey(r);
    return out;
}

std::string storeKey(const Resolved &r) {
    std::string k = r.name + "@" + r.version;
    for (auto &[d, v] : r.deps) k += "+" + d + "@" + v;  // built against these
    return k;
}

/* ---------------------------------------------------------------- build */
static std::string fmtSeconds(double s) {
    char buf[32];
    if (s < 60) std::snprintf(buf, sizeof buf, "%.0fs", s);
    else std::snprintf(buf, sizeof buf, "%dm%02ds", static_cast<int>(s) / 60, static_cast<int>(s) % 60);
    return buf;
}

static std::string subst(std::string s, const std::string &version) {
    for (size_t at; (at = s.find("{version}")) != std::string::npos;) s.replace(at, 9, version);
    return s;
}

void Project::build(std::vector<Resolved> &pkgs) {
    std::map<std::string, const Resolved *> byName;
    for (auto &r : pkgs) byName[r.name] = &r;

    for (auto &r : pkgs) {
        const PkgInfo &p = pkg(r.name);
        if (r.system) {
            info(dim("  · " + r.name + "@" + r.version + " (already on this system)"));
            continue;
        }
        fs::path marker = r.prefix / ".expresspp-built.json";
        if (fs::exists(marker)) {
            std::string builtCommit = Json::parse(readFile(marker))["commit"].str();
            if (r.commit.empty() || builtCommit.empty() || builtCommit == r.commit) {
                if (r.commit.empty()) r.commit = builtCommit;
                info(dim("  · " + r.name + "@" + r.version + " (cached)"));
                continue;
            }
            warn(r.name + "@" + r.version + ": cached build is from another commit, building again");
            fs::remove_all(r.prefix);
        }

        // every prefix this one builds against (transitively)
        std::vector<std::string> depPrefixes;
        std::set<std::string> seen;
        std::function<void(const std::string &)> collect = [&](const std::string &n) {
            for (auto &[d, v] : byName.at(n)->deps) {
                if (!seen.insert(d).second) continue;
                collect(d);
                if (!byName.at(d)->system) depPrefixes.push_back(byName.at(d)->prefix.string());
            }
        };
        collect(r.name);

        auto t0 = std::chrono::steady_clock::now();
        std::cout << "  📦 " << bold(r.name + "@" + r.version) << " building..." << std::flush;
        fs::path tmp = cacheRoot() / "tmp" / storeKey(r);
        fs::path log = cacheRoot() / "logs" / (storeKey(r) + ".log");
        fs::remove_all(tmp);
        fs::create_directories(tmp);
        fs::create_directories(log.parent_path());
        fs::remove(log);
        auto failed = [&](const std::string &step) {
            std::cout << std::endl;
            throw Fatal(r.name + "@" + r.version + ": " + step + " failed. Last lines of " + log.string() + ":\n" + tail(log, 25));
        };

        fs::path src;
        if (p.kind == "tarball") {
            std::string url = subst(p.tarballUrl, r.version);
            fs::path file = cacheRoot() / "downloads" / fs::path(url).filename();
            fs::create_directories(file.parent_path());
            if (!fs::exists(file)) {
                int c = which("curl") ? run({"curl", "-fsSL", "-o", file.string() + ".part", url}, "", false, log.string()).code
                                      : run({"wget", "-q", "-O", file.string() + ".part", url}, "", false, log.string()).code;
                if (c != 0) failed("download of " + url);
                fs::rename(file.string() + ".part", file);
            }
            if (run({"tar", "-xzf", file.string(), "-C", tmp.string()}, "", false, log.string()).code != 0) failed("unpacking");
            for (auto &e : fs::directory_iterator(tmp))
                if (e.is_directory()) src = e.path();
        } else {
            src = tmp / "src";
            if (run({"git", "-c", "advice.detachedHead=false", "clone", "--quiet", "--depth", "1", "--branch",
                     "v" + r.version, r.url, src.string()},
                    "", false, log.string())
                    .code != 0)
                failed("git clone");
            auto head = run({"git", "rev-parse", "HEAD"}, src.string(), true);
            std::string sha = head.out.substr(0, head.out.find_first_of("\r\n"));
            if (!r.commit.empty() && sha != r.commit) {
                std::cout << std::endl;
                throw Fatal("tag v" + r.version + " of " + r.name + " now points to " + sha.substr(0, 12) +
                            ", but the lock file says " + r.commit.substr(0, 12) +
                            ".\n  Someone moved the tag. If you trust the new code: expresspp update " + r.name);
            }
            r.commit = sha;
        }

        std::string prefixPath;
        for (auto &d : depPrefixes) prefixPath += (prefixPath.empty() ? "" : ";") + d;
        std::vector<std::string> conf = {"cmake", "-S", src.string(), "-B", (tmp / "build").string(),
                                         "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_INSTALL_PREFIX=" + r.prefix.string(),
                                         "-DCMAKE_PREFIX_PATH=" + prefixPath, "-Wno-dev"};
        for (auto &a : p.cmakeArgs) conf.push_back(subst(a, r.version));
        if (run(conf, "", false, log.string()).code != 0) failed("cmake configure");
        if (run({"cmake", "--build", (tmp / "build").string(), "--parallel", std::to_string(jobs())}, "", false, log.string()).code != 0)
            failed("build");
        fs::create_directories(r.prefix);
        if (run({"cmake", "--install", (tmp / "build").string()}, "", false, log.string()).code != 0) failed("install");

        Json m = Json::object();
        m["name"] = r.name;
        m["version"] = r.version;
        m["commit"] = r.commit;
        Json deps = Json::object();
        for (auto &[d, v] : r.deps) deps[d] = v;
        m["dependencies"] = deps;
        std::time_t now = std::time(nullptr);
        char when[32];
        std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&now));
        m["builtAt"] = std::string(when);
        writeFile(marker, m.dump() + "\n");
        fs::remove_all(tmp);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::cout << " " << green("done") << dim(" (" + fmtSeconds(secs) + ")") << std::endl;
    }
}

/* ---------------------------------------------------------------- lock + cmake */
void Project::writeLock(const std::vector<Resolved> &pkgs) {
    Json l = Json::object();
    l["name"] = manifest["name"].str("app");
    l["version"] = manifest["version"].str("0.0.0");
    l["lockfileVersion"] = 1;
    std::vector<const Resolved *> sorted;
    for (auto &r : pkgs) sorted.push_back(&r);
    std::sort(sorted.begin(), sorted.end(), [](auto *a, auto *b) { return a->name < b->name; });
    Json packages = Json::object();
    for (auto *r : sorted) {
        Json e = Json::object();
        e["version"] = r->version;
        e["resolved"] = r->url + (r->commit.empty() ? "" : "#v" + r->version);
        if (!r->commit.empty()) e["commit"] = r->commit;
        if (r->dev) e["dev"] = true;
        if (!r->deps.empty()) {
            Json d = Json::object();
            for (auto &[k, v] : r->deps) d[k] = v;
            e["dependencies"] = d;
        }
        packages[r->name] = e;
    }
    l["packages"] = packages;
    std::string text = l.dump() + "\n";
    if (!fs::exists(lockPath()) || readFile(lockPath()) != text) writeFile(lockPath(), text);
    lock = l;
}

static std::string cmq(const std::string &s) {  // CMake quoted argument
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\' || c == '$') out += '\\';
        out += c;
    }
    return out + "\"";
}

void Project::writeCMake(const std::vector<Resolved> &pkgs) {
    std::set<std::string> present;
    for (auto &r : pkgs) present.insert(r.name);
    std::ostringstream o;
    o << "# Generated by `expresspp install`. Do not edit, do not commit (commit expresspp-lock.json instead).\n"
      << "# Your CMakeLists.txt includes this file; link your program to `expresspp_deps`.\n\n";
    o << "list(PREPEND CMAKE_PREFIX_PATH";
    for (auto it = pkgs.rbegin(); it != pkgs.rend(); ++it)
        if (!it->system) o << "\n  " << cmq(it->prefix.string());
    o << ")\n\n";
    std::vector<std::string> targets;
    for (auto &r : pkgs) {
        const PkgInfo &p = pkg(r.name);
        if (!r.direct || p.kind != "lib") continue;
        o << "find_package(" << p.cmakePackage << " CONFIG REQUIRED)  # " << r.name << "@" << r.version << "\n";
        for (auto &t : p.targets) targets.push_back(t);
        for (auto &[opt, extra] : p.withOptional)
            if (present.count(opt))
                for (auto &t : extra) targets.push_back(t);
    }
    o << "\nif(NOT TARGET expresspp_deps)\n  add_library(expresspp_deps INTERFACE)\n";
    if (!targets.empty()) {
        o << "  target_link_libraries(expresspp_deps INTERFACE";
        for (auto &t : targets) o << "\n    " << t;
        o << ")\n";
    }
    o << "endif()\n";
    fs::path out = dir / ".expresspp" / "deps.cmake";
    std::string text = o.str();
    if (!fs::exists(out) || readFile(out) != text) writeFile(out, text);

    // tools: .expresspp/bin/<program>
    fs::path bin = dir / ".expresspp" / "bin";
    fs::remove_all(bin);
    for (auto &r : pkgs) {
        const PkgInfo &p = pkg(r.name);
        if (p.kind != "tool" || p.bin.empty()) continue;
        fs::create_directories(bin);
        fs::create_symlink(r.prefix / "bin" / p.bin, bin / p.bin);
    }
}

bool Project::ensureCMakeHook() {
    fs::path f = dir / "CMakeLists.txt";
    if (!fs::exists(f)) return false;
    std::string text = readFile(f);
    if (text.find(".expresspp/deps.cmake") != std::string::npos) return false;
    std::regex projectLine(R"((^|\n)[ \t]*project[ \t]*\([^)]*\)[^\n]*\n)", std::regex::icase);
    std::smatch m;
    std::string hook = "include(${CMAKE_SOURCE_DIR}/.expresspp/deps.cmake OPTIONAL)  # packages from `expresspp install`\n";
    if (std::regex_search(text, m, projectLine)) {
        size_t at = static_cast<size_t>(m.position(0) + m.length(0));
        text.insert(at, hook);
    } else {
        text = hook + text;
    }
    writeFile(f, text);
    return true;
}

}  // namespace cli
