#pragma once
// Versions and ranges, npm style:  1.2.3   ^1.2.3   ~1.2.3   >=1.2.3   <2.0.0   1.x   *   latest
//   ^1.2.3 = >=1.2.3 <2.0.0      ^0.4.2 = >=0.4.2 <0.5.0      ^0.0.3 = >=0.0.3 <0.0.4
//   ~1.2.3 = >=1.2.3 <1.3.0      "1.x" / "1" = >=1.0.0 <2.0.0  "0.4.x" = >=0.4.0 <0.5.0
//   ">=1.2.0 <1.5.0" (space = and),  "^1.0.0 || ^2.0.0" (|| = or)
#include <algorithm>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace cli {

struct Version {
    int major = 0, minor = 0, patch = 0;
    std::string pre;  // "beta.1" (sorts before the release)

    static std::optional<Version> parse(std::string s) {
        if (!s.empty() && (s[0] == 'v' || s[0] == 'V' || s[0] == '=')) s = s.substr(1);
        Version v;
        auto dash = s.find('-');
        if (dash != std::string::npos) {
            v.pre = s.substr(dash + 1);
            s = s.substr(0, dash);
        }
        auto plus = v.pre.find('+');
        if (plus != std::string::npos) v.pre = v.pre.substr(0, plus);
        int parts[3] = {0, 0, 0};
        size_t i = 0;
        for (int k = 0; k < 3; k++) {
            if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) return std::nullopt;
            size_t j = i;
            while (j < s.size() && std::isdigit(static_cast<unsigned char>(s[j]))) j++;
            parts[k] = std::stoi(s.substr(i, j - i));
            i = j;
            if (k < 2) {
                if (i >= s.size() || s[i] != '.') return std::nullopt;
                i++;
            }
        }
        if (i != s.size()) return std::nullopt;
        v.major = parts[0];
        v.minor = parts[1];
        v.patch = parts[2];
        return v;
    }
    std::string str() const {
        return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch) + (pre.empty() ? "" : "-" + pre);
    }
    friend bool operator<(const Version &a, const Version &b) {
        if (std::tie(a.major, a.minor, a.patch) != std::tie(b.major, b.minor, b.patch))
            return std::tie(a.major, a.minor, a.patch) < std::tie(b.major, b.minor, b.patch);
        if (a.pre.empty() != b.pre.empty()) return !a.pre.empty();  // 1.0.0-beta < 1.0.0
        return a.pre < b.pre;
    }
    friend bool operator==(const Version &a, const Version &b) {
        return std::tie(a.major, a.minor, a.patch, a.pre) == std::tie(b.major, b.minor, b.patch, b.pre);
    }
    friend bool operator<=(const Version &a, const Version &b) { return a < b || a == b; }
};

class Range {
  public:
    // throws std::invalid_argument for something that is not a range
    static Range parse(const std::string &text) {
        Range r;
        r.text_ = text;
        std::string t = text;
        size_t pos = 0;
        while (true) {  // split on ||
            size_t bar = t.find("||", pos);
            std::string part = t.substr(pos, bar == std::string::npos ? std::string::npos : bar - pos);
            r.sets_.push_back(parseSet(part));
            if (bar == std::string::npos) break;
            pos = bar + 2;
        }
        return r;
    }
    bool matches(const Version &v) const {
        for (const auto &set : sets_) {
            bool ok = true;
            for (const auto &c : set) ok = ok && c.test(v);
            // pre-releases only match when the range itself names one of the same x.y.z
            if (ok && !v.pre.empty()) {
                ok = false;
                for (const auto &c : set)
                    if (!c.v.pre.empty() && c.v.major == v.major && c.v.minor == v.minor && c.v.patch == v.patch) ok = true;
            }
            if (ok) return true;
        }
        return false;
    }
    std::optional<Version> best(const std::vector<Version> &available) const {
        std::optional<Version> out;
        for (const auto &v : available)
            if (matches(v) && (!out || *out < v)) out = v;
        return out;
    }
    const std::string &text() const { return text_; }

  private:
    struct Cmp {
        enum Op { GE, GT, LE, LT, EQ } op;
        Version v;
        bool test(const Version &x) const {
            switch (op) {
                case GE: return v <= x;
                case GT: return v < x;
                case LE: return x <= v;
                case LT: return x < v;
                default: return x == v;
            }
        }
    };
    std::string text_;
    std::vector<std::vector<Cmp>> sets_;

    // "1", "1.2", "1.x", "1.2.*" -> lower bound + upper bound
    static bool partial(const std::string &s, std::vector<Cmp> &out) {
        std::vector<std::string> p;
        std::stringstream ss(s);
        std::string item;
        while (std::getline(ss, item, '.')) p.push_back(item);
        auto wild = [](const std::string &x) { return x == "x" || x == "X" || x == "*"; };
        if (p.empty() || p.size() > 3) return false;
        for (auto &x : p)
            if (!wild(x) && (x.empty() || !std::all_of(x.begin(), x.end(), ::isdigit))) return false;
        size_t n = 0;
        while (n < p.size() && !wild(p[n])) n++;
        if (n == 3) return false;  // full version: not partial
        for (size_t k = n; k < p.size(); k++)
            if (!wild(p[k])) return false;
        if (n == 0) return true;  // "*"
        Version lo{std::stoi(p[0]), n > 1 ? std::stoi(p[1]) : 0, 0, ""};
        Version hi = lo;
        if (n == 1) hi = {lo.major + 1, 0, 0, ""};
        else hi = {lo.major, lo.minor + 1, 0, ""};
        out.push_back({Cmp::GE, lo});
        out.push_back({Cmp::LT, hi});
        return true;
    }

    static std::vector<Cmp> parseSet(const std::string &part) {
        std::vector<Cmp> out;
        std::stringstream ss(part);
        std::string tok;
        while (ss >> tok) {
            if (tok == "*" || tok == "latest" || tok == "x" || tok == "X") continue;
            if (tok[0] == '^' || tok[0] == '~') {
                bool caret = tok[0] == '^';
                auto v = Version::parse(tok.substr(1));
                if (!v) {
                    if (partial(tok.substr(1), out)) continue;
                    throw std::invalid_argument("bad version range: " + part);
                }
                Version hi;
                if (caret) {
                    if (v->major > 0) hi = {v->major + 1, 0, 0, ""};
                    else if (v->minor > 0) hi = {0, v->minor + 1, 0, ""};
                    else hi = {0, 0, v->patch + 1, ""};
                } else {
                    hi = {v->major, v->minor + 1, 0, ""};
                }
                out.push_back({Cmp::GE, *v});
                out.push_back({Cmp::LT, hi});
                continue;
            }
            Cmp::Op op = Cmp::EQ;
            size_t skip = 0;
            if (tok.rfind(">=", 0) == 0) op = Cmp::GE, skip = 2;
            else if (tok.rfind("<=", 0) == 0) op = Cmp::LE, skip = 2;
            else if (tok[0] == '>') op = Cmp::GT, skip = 1;
            else if (tok[0] == '<') op = Cmp::LT, skip = 1;
            else if (tok[0] == '=') skip = 1;
            std::string rest = tok.substr(skip);
            if (auto v = Version::parse(rest)) {
                out.push_back({op, *v});
            } else if (op == Cmp::EQ && partial(rest, out)) {
            } else {
                throw std::invalid_argument("bad version range: " + part);
            }
        }
        return out;
    }
};

}  // namespace cli
