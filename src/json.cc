#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace cli {

namespace {
struct Parser {
    const std::string &s;
    size_t i = 0;
    [[noreturn]] void fail(const std::string &m) {
        size_t line = 1;
        for (size_t k = 0; k < i && k < s.size(); k++) line += s[k] == '\n';
        throw std::runtime_error("JSON error (line " + std::to_string(line) + "): " + m);
    }
    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
    }
    bool eat(char c) {
        ws();
        if (i < s.size() && s[i] == c) {
            i++;
            return true;
        }
        return false;
    }
    void expect(char c) {
        if (!eat(c)) fail(std::string("expected '") + c + "'");
    }
    static void utf8(std::string &out, unsigned cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    unsigned hex4() {
        if (i + 4 > s.size()) fail("bad \\u escape");
        unsigned v = static_cast<unsigned>(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
        i += 4;
        return v;
    }
    std::string string() {
        expect('"');
        std::string out;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i >= s.size()) fail("bad escape");
            char e = s[i++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, cp);
                    break;
                }
                default: out += e;
            }
        }
        if (i >= s.size()) fail("unterminated string");
        i++;
        return out;
    }
    Json value() {
        ws();
        if (i >= s.size()) fail("unexpected end");
        char c = s[i];
        if (c == '{') {
            i++;
            Json o = Json::object();
            if (eat('}')) return o;
            do {
                ws();
                std::string k = string();
                expect(':');
                o[k] = value();
            } while (eat(','));
            expect('}');
            return o;
        }
        if (c == '[') {
            i++;
            Json a = Json::array();
            if (eat(']')) return a;
            do a.push(value());
            while (eat(','));
            expect(']');
            return a;
        }
        if (c == '"') return Json(string());
        if (s.compare(i, 4, "true") == 0) {
            i += 4;
            return Json(true);
        }
        if (s.compare(i, 5, "false") == 0) {
            i += 5;
            return Json(false);
        }
        if (s.compare(i, 4, "null") == 0) {
            i += 4;
            return Json();
        }
        char *end = nullptr;
        double d = std::strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i) fail(std::string("unexpected '") + c + "'");
        i = static_cast<size_t>(end - s.c_str());
        return Json(d);
    }
};

void quote(std::string &out, const std::string &s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}
}  // namespace

Json Json::parse(const std::string &text) {
    Parser p{text};
    Json v = p.value();
    p.ws();
    if (p.i != text.size()) p.fail("extra text after the JSON");
    return v;
}

void Json::dumpTo(std::string &out, int indent, int level) const {
    auto nl = [&](int lv) {
        if (indent <= 0) return;
        out += '\n';
        out.append(static_cast<size_t>(indent * lv), ' ');
    };
    if (isNull()) out += "null";
    else if (isBool()) out += boolean() ? "true" : "false";
    else if (isNumber()) {
        double d = number();
        char buf[32];
        if (std::floor(d) == d && std::fabs(d) < 1e15) std::snprintf(buf, sizeof buf, "%.0f", d);
        else std::snprintf(buf, sizeof buf, "%.17g", d);
        out += buf;
    } else if (isString()) quote(out, str());
    else if (isArray()) {
        const auto &a = arr();
        if (a.empty()) {
            out += "[]";
            return;
        }
        out += '[';
        for (size_t k = 0; k < a.size(); k++) {
            if (k) out += ',';
            nl(level + 1);
            a[k].dumpTo(out, indent, level + 1);
        }
        nl(level);
        out += ']';
    } else {
        const auto &o = obj();
        if (o.empty()) {
            out += "{}";
            return;
        }
        out += '{';
        for (size_t k = 0; k < o.size(); k++) {
            if (k) out += ',';
            nl(level + 1);
            quote(out, o[k].first);
            out += indent > 0 ? ": " : ":";
            o[k].second.dumpTo(out, indent, level + 1);
        }
        nl(level);
        out += '}';
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

}  // namespace cli
