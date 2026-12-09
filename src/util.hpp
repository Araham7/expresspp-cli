#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace cli {
namespace fs = std::filesystem;

// ---- output ----
extern bool gColor, gVerbose;
std::string paint(const char *code, const std::string &s);
inline std::string bold(const std::string &s) { return paint("1", s); }
inline std::string green(const std::string &s) { return paint("32", s); }
inline std::string red(const std::string &s) { return paint("31", s); }
inline std::string yellow(const std::string &s) { return paint("33", s); }
inline std::string cyan(const std::string &s) { return paint("36", s); }
inline std::string dim(const std::string &s) { return paint("2", s); }
void info(const std::string &s);
void ok(const std::string &s);
void warn(const std::string &s);
void verbose(const std::string &s);

struct Fatal : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---- processes ----
struct ProcResult {
    int code = -1;
    std::string out;  // stdout + stderr when capturing
};
// run argv (no shell). capture=true: output returned; logFile: output appended there; else inherits the terminal
ProcResult run(const std::vector<std::string> &argv, const std::string &cwd = "", bool capture = false,
               const std::string &logFile = "");
bool which(const std::string &program);
// run through /bin/sh (for user scripts in expresspp.json); returns the exit code
int shell(const std::string &command, const std::string &cwd);

// ---- files ----
std::string readFile(const fs::path &p);
void writeFile(const fs::path &p, const std::string &text);       // atomic (tmp + rename)
std::string tail(const fs::path &p, size_t lines);
fs::path homeDir();
fs::path storeDir();  // $EXPRESSPP_HOME/store  (default ~/.cache/expresspp/store)
fs::path cacheRoot();
int jobs();           // -j for builds
}  // namespace cli
