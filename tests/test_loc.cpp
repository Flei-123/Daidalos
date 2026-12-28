// The language rules without a game: fallback, plurals, placeholders, loc.check and the pseudo language.
#include "dai_loc.h"

#include <cstdio>
#include <string>

using namespace dailoc;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...)                                                                    \
    do {                                                                                    \
        if (cond) ++g_pass;                                                                 \
        else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

static std::string table(const char *language, const char *entries) {
    return std::string("daidalos-strings 1\nlang ") + language + "\nname x\n" + entries;
}

static daiui::Value args(double count) {
    daiui::Value map;
    map.type = daiui::Value::MAP;
    map.map.emplace_back("count", daiui::Value(count));
    return map;
}

static int of_kind(const std::vector<Finding> &findings, const char *kind) {
    int n = 0;
    for (const Finding &f : findings) n += f.kind == kind;
    return n;
}

static void test_lookup() {
    CHECK(fallback_chain("de-AT") == (std::vector<std::string>{ "de-AT", "de", "en" }), "chain");
    Catalog catalog;
    int logged = 0;
    catalog.load("de-AT",
                 [](const std::string &code) {
                     if (code == "de") return table("de", "coins.one {count} Münze\ncoins.other {count} Münzen\n");  // english: ok (German test data)
                     return code == "en" ? table("en", "only.english Yes\n") : std::string();
                 },
                 [&](const std::string &) { ++logged; });
    const daiui::Value one = args(1), three = args(3);
    CHECK(catalog.text("@coins", &one) == "1 Münze", "one: %s", catalog.text("@coins", &one).c_str());   // english: ok
    CHECK(catalog.text("@coins", &three) == "3 Münzen", "other: %s", catalog.text("@coins", &three).c_str());   // english: ok
    CHECK(catalog.text("@only.english", nullptr) == "Yes", "English stands in");
    CHECK(catalog.text("@ui.back", nullptr) != "ui.back", "the engine brings its words");
    CHECK(catalog.text("plain", nullptr) == "plain", "words stay words");
    catalog.text("@nobody", nullptr);
    catalog.text("@nobody", nullptr);
    CHECK(logged == 1, "a missing key is logged once, not %d times", logged);
}

static void test_check() {
    CheckInput input;
    input.tables["en"] = { { "a", "{n} left" }, { "lone", "x" }, { "hi.sound", "hi_en" } , { "hi", "Hi" } };
    input.tables["de"] = { { "a", "noch da" } };
    input.sources = { { "s.js", "kit.say('@hi');\nui.text({ text: '@a' });\nkit.note('Plain words');\n" "// script door.js{locked=@lone}\n  script x.js{locked=@lone}\n" } };
    input.sound_banks = "{\"name\": \"hi_en\"}";
    const std::vector<Finding> found = check(input);
    CHECK(of_kind(found, "hardcoded") == 1, "hardcoded");
    CHECK(of_kind(found, "placeholders") == 1, "placeholders");
    CHECK(of_kind(found, "missing") > 0, "missing");
    CHECK(of_kind(found, "recording") > 0, "recording");
    CHECK(of_kind(found, "unused") == 0, "unused: %d", of_kind(found, "unused"));
}

static void test_pseudo() {
    const std::string out = pseudo_text("Coins: {count}");
    CHECK(out.find("{count}") != std::string::npos, "placeholder stays: %s", out.c_str());
    CHECK(out.size() > std::string("Coins: {count}").size() + 2, "longer: %s", out.c_str());
    Words words;
    std::string error;
    CHECK(parse_table(pseudo_table({ { "x.sound", "x_en" } }), &words, nullptr, &error), "parses: %s", error.c_str());
    CHECK(words["x.sound"] == "x_en", "a sound name is not touched");
}

int main() {
    test_lookup();
    test_check();
    test_pseudo();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
