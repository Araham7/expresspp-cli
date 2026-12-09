// Unit tests: semver ranges, JSON round trip.
#include <iostream>

#include "json.hpp"
#include "semver.hpp"

using namespace cli;
static int pass = 0, fail = 0;
#define CHECK(c, name)                                                  \
    do {                                                                \
        if (c) pass++;                                                  \
        else {                                                          \
            fail++;                                                     \
            std::cout << "FAIL: " << name << "  (" #c ")\n";            \
        }                                                               \
    } while (0)

static bool m(const char *range, const char *v) { return Range::parse(range).matches(*Version::parse(v)); }

int main() {
    // versions
    CHECK(Version::parse("v1.2.3")->str() == "1.2.3", "parse v-prefix");
    CHECK(!Version::parse("1.2"), "partial is not a version");
    CHECK(*Version::parse("1.2.3") < *Version::parse("1.10.0"), "numeric compare");
    CHECK(*Version::parse("1.0.0-beta") < *Version::parse("1.0.0"), "prerelease before release");

    // caret (npm semantics)
    CHECK(m("^1.2.3", "1.9.9") && !m("^1.2.3", "2.0.0") && !m("^1.2.3", "1.2.2"), "^1.2.3");
    CHECK(m("^0.4.2", "0.4.9") && !m("^0.4.2", "0.5.0"), "^0.4.2 stays in 0.4");
    CHECK(m("^0.0.3", "0.0.3") && !m("^0.0.3", "0.0.4"), "^0.0.3 exact patch");
    // tilde
    CHECK(m("~1.2.3", "1.2.9") && !m("~1.2.3", "1.3.0"), "~1.2.3");
    // exact, comparators, wildcards
    CHECK(m("1.2.3", "1.2.3") && !m("1.2.3", "1.2.4"), "exact");
    CHECK(m(">=1.2.0 <1.5.0", "1.4.9") && !m(">=1.2.0 <1.5.0", "1.5.0"), "and");
    CHECK(m("^1.0.0 || ^2.0.0", "2.3.0") && !m("^1.0.0 || ^2.0.0", "3.0.0"), "or");
    CHECK(m("*", "9.9.9") && m("latest", "0.0.1"), "* / latest");
    CHECK(m("1.x", "1.7.0") && !m("1.x", "2.0.0") && m("0.4.x", "0.4.7") && !m("0.4.x", "0.5.0"), "x ranges");
    CHECK(!m("^1.0.0", "1.1.0-beta"), "no prerelease unless asked");
    CHECK(m(">=1.1.0-beta", "1.1.0-beta"), "prerelease when asked");
    bool threw = false;
    try {
        Range::parse("^abc");
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw, "bad range throws");
    auto best = Range::parse("^0.2.0").best({*Version::parse("0.1.9"), *Version::parse("0.2.1"), *Version::parse("0.2.2"),
                                               *Version::parse("0.3.0")});
    CHECK(best && best->str() == "0.2.2", "best() picks newest match");

    // JSON
    auto j = Json::parse(R"({"b": 1, "a": [true, null, "x\"y", 2.5], "c": {"u": "é😀"}})");
    CHECK(j.obj()[0].first == "b", "object keeps key order");
    CHECK(j["a"].arr()[2].str() == "x\"y" && j["a"].arr()[3].number() == 2.5, "array values");
    CHECK(j["c"]["u"].str() == "é😀", "unicode escapes");
    CHECK(Json::parse(j.dump()).dump() == j.dump(), "dump -> parse round trip");
    j["new"] = "v";
    CHECK(j.obj().back().first == "new", "new keys go to the end");
    threw = false;
    try {
        Json::parse("{\"a\": }");
    } catch (const std::runtime_error &) {
        threw = true;
    }
    CHECK(threw, "bad JSON throws");

    std::cout << pass << " passed, " << fail << " failed\n";
    return fail ? 1 : 0;
}
