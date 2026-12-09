#pragma once
// The package registry: which packages exist, where they live and how to build them.
// Built in; extra / changed entries can come from ~/.config/expresspp/registry.json (same shape).
#include <map>
#include <string>
#include <vector>

namespace cli {

struct PkgInfo {
    std::string name;
    std::string description;
    std::string kind = "lib";  // "lib" (CMake package) | "tool" (a program, e.g. nodemonpp) | "tarball" (3rd party source)
    std::string repo;          // git URL (lib / tool)
    std::string cmakePackage;  // find_package(<this>)
    std::vector<std::string> targets;                      // what you link
    std::map<std::string, std::string> deps;               // always needed: name -> range
    std::map<std::string, std::vector<std::string>> withOptional;  // optional dep present -> extra targets
    std::vector<std::string> cmakeArgs;                    // -D... when building it
    std::string bin;                                       // tool: program name in <prefix>/bin
    // tarball packages
    std::string tarballVersion, tarballUrl;                // url may contain {version}
    std::vector<std::string> systemGlobs;                  // already installed if one of these exists
    bool hidden = false;                                   // internal dependency (not listed in search)
    std::string node;                                      // the npm package it mirrors (for docs / search)
};

const std::map<std::string, PkgInfo> &registry();
const PkgInfo &pkg(const std::string &name);  // throws Fatal with a "did you mean" hint
std::string defaultOwner();                   // GitHub owner of the packages (EXPRESSPP_GITHUB or Araham7)
std::string gitUrl(const std::string &repo);  // where a repo lives (EXPRESSPP_GIT_BASE overrides GitHub)

}  // namespace cli
