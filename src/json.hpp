#pragma once
// Tiny JSON (no dependencies): parse, edit, pretty-print. Objects keep their key order,
// so editing expresspp.json does not shuffle the user's file.
#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace cli {

class Json {
  public:
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;

    Json() : v_(nullptr) {}
    Json(std::nullptr_t) : v_(nullptr) {}
    Json(bool b) : v_(b) {}
    Json(int i) : v_(static_cast<double>(i)) {}
    Json(double d) : v_(d) {}
    Json(const char *s) : v_(std::string(s)) {}
    Json(std::string s) : v_(std::move(s)) {}
    static Json array() { Json j; j.v_ = Array{}; return j; }
    static Json object() { Json j; j.v_ = Object{}; return j; }

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(v_); }
    bool isBool() const { return std::holds_alternative<bool>(v_); }
    bool isNumber() const { return std::holds_alternative<double>(v_); }
    bool isString() const { return std::holds_alternative<std::string>(v_); }
    bool isArray() const { return std::holds_alternative<Array>(v_); }
    bool isObject() const { return std::holds_alternative<Object>(v_); }

    std::string str(const std::string &def = "") const { return isString() ? std::get<std::string>(v_) : def; }
    bool boolean(bool def = false) const { return isBool() ? std::get<bool>(v_) : def; }
    double number(double def = 0) const { return isNumber() ? std::get<double>(v_) : def; }

    Array &arr() {
        if (!isArray()) v_ = Array{};
        return std::get<Array>(v_);
    }
    const Array &arr() const {
        static const Array empty;
        return isArray() ? std::get<Array>(v_) : empty;
    }
    Object &obj() {
        if (!isObject()) v_ = Object{};
        return std::get<Object>(v_);
    }
    const Object &obj() const {
        static const Object empty;
        return isObject() ? std::get<Object>(v_) : empty;
    }

    bool has(const std::string &k) const {
        for (auto &kv : obj())
            if (kv.first == k) return true;
        return false;
    }
    Json &operator[](const std::string &k) {
        auto &o = obj();
        for (auto &kv : o)
            if (kv.first == k) return kv.second;
        o.emplace_back(k, Json());
        return o.back().second;
    }
    const Json &operator[](const std::string &k) const {
        static const Json null;
        for (auto &kv : obj())
            if (kv.first == k) return kv.second;
        return null;
    }
    bool erase(const std::string &k) {
        auto &o = obj();
        for (auto it = o.begin(); it != o.end(); ++it)
            if (it->first == k) {
                o.erase(it);
                return true;
            }
        return false;
    }
    void push(Json v) { arr().push_back(std::move(v)); }

    static Json parse(const std::string &text);
    std::string dump(int indent = 2) const;

  private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> v_;
    void dumpTo(std::string &out, int indent, int level) const;
};

}  // namespace cli
