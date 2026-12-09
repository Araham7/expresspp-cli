#pragma once
// A project (expresspp.json + expresspp-lock.json) and installing its packages.
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "json.hpp"
#include "semver.hpp"
#include "util.hpp"

namespace cli {

struct Resolved {
    std::string name;
    std::string version;
    std::string commit;  // git commit of the tag ("" for tarballs)
    std::string url;     // where it came from
    bool dev = false;    // only in devDependencies (directly or through dev packages)
    bool direct = false;
    bool system = false;                       // tarball package that is already installed on this machine
    std::map<std::string, std::string> deps;   // name -> resolved version (incl. optional ones that are present)
    fs::path prefix;                           // install prefix in the store
};

class Project {
  public:
    explicit Project(fs::path dir);
    static std::optional<fs::path> find(fs::path from);  // walks up to the folder with expresspp.json

    fs::path dir;
    Json manifest;  // expresspp.json
    Json lock;      // expresspp-lock.json (null if missing)

    fs::path manifestPath() const { return dir / "expresspp.json"; }
    fs::path lockPath() const { return dir / "expresspp-lock.json"; }
    void save() const;  // expresspp.json

    // name -> range (dependencies + devDependencies)
    std::map<std::string, std::string> direct(bool *anyDev = nullptr) const;
    bool isDev(const std::string &name) const;

    struct Options {
        bool useLock = true;               // keep locked versions when they still fit
        std::set<std::string> refresh;     // ignore the lock for these (update)
        bool frozen = false;               // ci: lock must cover everything, never touch the network for versions
        bool production = false;           // skip devDependencies
    };
    std::vector<Resolved> resolve(const Options &o);  // topological order (dependencies first)
    void build(std::vector<Resolved> &pkgs);           // into the store (skips what is built already)
    void writeLock(const std::vector<Resolved> &pkgs);
    void writeCMake(const std::vector<Resolved> &pkgs);  // .expresspp/deps.cmake + bin links
    bool ensureCMakeHook();                              // adds include(.expresspp/deps.cmake) if missing
};

// versions published for a package (git tags vX.Y.Z), cached per run; commit of each
struct Published {
    std::vector<Version> versions;
    std::map<std::string, std::string> commits;  // "1.2.3" -> sha
};
const Published &published(const std::string &name);

std::string storeKey(const Resolved &r);

}  // namespace cli
