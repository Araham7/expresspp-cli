#include "util.hpp"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

namespace cli {

bool gColor = isatty(1) && !std::getenv("NO_COLOR");
bool gVerbose = false;

std::string paint(const char *code, const std::string &s) { return gColor ? std::string("\033[") + code + "m" + s + "\033[0m" : s; }
void info(const std::string &s) { std::cout << s << std::endl; }
void ok(const std::string &s) { std::cout << green("✔ ") << s << std::endl; }
void warn(const std::string &s) { std::cerr << yellow("⚠ ") << s << std::endl; }
void verbose(const std::string &s) {
    if (gVerbose) std::cerr << dim("  $ " + s) << std::endl;
}

ProcResult run(const std::vector<std::string> &argv, const std::string &cwd, bool capture, const std::string &logFile) {
    if (gVerbose) {
        std::string line;
        for (auto &a : argv) line += a + " ";
        verbose(line + (cwd.empty() ? "" : "(in " + cwd + ")"));
    }
    int pipefd[2] = {-1, -1};
    if (capture && pipe(pipefd) != 0) throw Fatal("pipe() failed");
    int logfd = -1;
    if (!logFile.empty()) {
        logfd = open(logFile.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (logfd < 0) throw Fatal("cannot write " + logFile);
    }
    pid_t pid = fork();
    if (pid < 0) throw Fatal("fork() failed");
    if (pid == 0) {
        if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(127);
        if (capture) {
            dup2(pipefd[1], 1);
            dup2(pipefd[1], 2);
            close(pipefd[0]);
            close(pipefd[1]);
        } else if (logfd >= 0) {
            dup2(logfd, 1);
            dup2(logfd, 2);
        }
        std::vector<char *> args;
        for (auto &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        execvp(args[0], args.data());
        _exit(127);
    }
    ProcResult r;
    if (capture) {
        close(pipefd[1]);
        char buf[4096];
        ssize_t n;
        while ((n = read(pipefd[0], buf, sizeof buf)) > 0) r.out.append(buf, static_cast<size_t>(n));
        close(pipefd[0]);
    }
    if (logfd >= 0) close(logfd);
    int status = 0;
    waitpid(pid, &status, 0);
    r.code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return r;
}

bool which(const std::string &program) {
    const char *path = std::getenv("PATH");
    if (!path) return false;
    std::stringstream ss(path);
    std::string dir;
    while (std::getline(ss, dir, ':'))
        if (!dir.empty() && access((dir + "/" + program).c_str(), X_OK) == 0) return true;
    return false;
}

int shell(const std::string &command, const std::string &cwd) {
    return run({"/bin/sh", "-c", command}, cwd).code;
}

std::string readFile(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw Fatal("cannot read " + p.string());
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void writeFile(const fs::path &p, const std::string &text) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f) throw Fatal("cannot write " + p.string());
        f << text;
    }
    fs::rename(tmp, p);
}

std::string tail(const fs::path &p, size_t lines) {
    std::ifstream f(p);
    std::deque<std::string> q;
    std::string line;
    while (std::getline(f, line)) {
        q.push_back(line);
        if (q.size() > lines) q.pop_front();
    }
    std::string out;
    for (auto &l : q) out += "    " + l + "\n";
    return out;
}

fs::path homeDir() {
    const char *h = std::getenv("HOME");
    return h ? fs::path(h) : fs::path("/tmp");
}

fs::path cacheRoot() {
    if (const char *e = std::getenv("EXPRESSPP_HOME")) return fs::path(e);
    if (const char *x = std::getenv("XDG_CACHE_HOME")) return fs::path(x) / "expresspp";
    return homeDir() / ".cache" / "expresspp";
}

fs::path storeDir() { return cacheRoot() / "store"; }

int jobs() {
    if (const char *j = std::getenv("EXPRESSPP_JOBS")) return std::max(1, std::atoi(j));
    unsigned n = std::thread::hardware_concurrency();
    return n ? static_cast<int>(n) : 2;
}

}  // namespace cli
