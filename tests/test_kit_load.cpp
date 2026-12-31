// A script compiles only the kit parts it uses (include/kit/loader.inl): what a script costs,
// that every part still arrives, and that nothing loads everything again.
#include "dai_script.h"
#include "dai_prelude.h"
#include "kit_parts.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) ++g_pass; \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const double MAX_START_MS = 4.0;
const size_t MAX_BYTES = 350 * 1024;

// The prelude wraps the engine's bindings; no game runs here, so empty ones stand in.
const char *const HOST_STUBS = "var node = {}, game = {}, input = {}, scene = {};";

dai_script *start() {
    char err[512] = { 0 };
    dai_script *s = dai_script_create(err, sizeof(err));
    if (s) dai_script_eval(s, HOST_STUBS, "stubs", err, sizeof(err));
    if (s && dai_script_prelude(s, err, sizeof(err)) != DAI_OK)
        CHECK(false, "prelude: %s", err);
    return s;
}

bool truth(dai_script *s, const std::string &expression) {
    char err[512] = { 0 };
    const std::string code = "state.answer = (" + expression + ") ? 1 : 0;";
    if (dai_script_eval(s, code.c_str(), "check", err, sizeof(err)) != DAI_OK) {
        std::printf("  %s\n", err);
        return false;
    }
    return dai_script_get_number(s, "answer", 0) == 1;
}

const char *const LOADED = "Object.keys(kit).filter(function (n) { return !Object.getOwnPropertyDescriptor(kit, n).get; })";

void test_the_cost_of_a_script() {
    double best = 1e9;          // the best of many: a busy machine only ever adds time
    size_t bytes = 0;
    for (int i = 0; i < 20; ++i) {
        const auto from = std::chrono::steady_clock::now();
        dai_script *s = start();
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
        bytes = dai_script_memory(s);
        dai_script_destroy(s);
    }
    std::printf("  a script: %.2f ms, %zu KB\n", best, bytes / 1024);
    CHECK(best < MAX_START_MS, "a script takes %.2f ms to start", best);
    CHECK(bytes < MAX_BYTES, "a script holds %zu KB", bytes / 1024);
}

void test_a_part_comes_with_its_first_name() {
    dai_script *s = start();
    const std::string loaded = LOADED;
    CHECK(truth(s, loaded + ".indexOf('follow') < 0 && " + loaded + ".indexOf('drive') < 0"), "parts were there before use");
    CHECK(truth(s, "typeof kit.follow === 'function'"), "kit.follow did not arrive");
    CHECK(truth(s, loaded + ".indexOf('lookAt') >= 0 && " + loaded + ".indexOf('drive') < 0"), "more or less than its part came");
    dai_script_destroy(s);
}

void test_every_part_has_a_way_in() {
    dai_script *s = start();
    CHECK(truth(s, "__kitParts().every(function (names) { return names.length > 0; })"), "a part no name leads to");
    CHECK(truth(s, "typeof kit.net.host === 'function'"), "kit.net did not arrive");
    dai_script_destroy(s);
}

void test_what_a_script_replaced_stays() {
    dai_script *s = start();
    CHECK(truth(s, "(kit.lookAt = 7, typeof kit.follow === 'function' && kit.lookAt === 7)"), "the part overwrote it");
    dai_script_destroy(s);
}

/* Loading a part may only fill the names announced for it: a definition the scan misses
 * would be unreachable until something else brought its part in. */
void test_every_part_arrives_whole() {
    dai_script *s = start();
    CHECK(truth(s, "(state.names = Object.keys(kit).sort().join(), state.globals = Object.keys(globalThis).sort().join(), true)"), "snapshot");
    CHECK(truth(s, "Object.keys(kit).every(function (n) { return kit[n] !== undefined; })"), "a name stayed empty");
    CHECK(truth(s, "Object.keys(kit).sort().join() === state.names"), "a part defines a name the loader does not announce");
    CHECK(truth(s, "Object.keys(globalThis).sort().join() === state.globals"), "a lazy part adds a global");
    CHECK(truth(s, std::string(LOADED) + ".length === Object.keys(kit).length"), "a part never loaded");
    dai_script_destroy(s);
}

void test_the_prelude_carries_no_lazy_part() {
    for (const dai_kit_part &part : DAI_KIT_PARTS)
        CHECK(!std::strstr(DAI_JS_PRELUDE, part.source), "%s is part of the prelude again", part.file);
}

} // namespace

int main() {
    test_the_cost_of_a_script();
    test_a_part_comes_with_its_first_name();
    test_every_part_has_a_way_in();
    test_what_a_script_replaced_stays();
    test_every_part_arrives_whole();
    test_the_prelude_carries_no_lazy_part();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
