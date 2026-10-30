// Scripted UI through QuickJS: bindings, hot reload, and error containment.
//
//   ./build/test_script [/tmp]

#include "dai_script.h"
#include "dai_ui.h"
#include "dai_font.h"
#include "dai_store_host.inl"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <string>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static uint32_t verts(dai_ui *ui) {
    const dai_ui_draw *d = nullptr;
    uint32_t n = dai_ui_draws(ui, &d), total = 0;
    for (uint32_t i = 0; i < n; ++i) total += d[i].count;
    return total;
}

static void write_file(const std::string &path, const char *text) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (f) { std::fwrite(text, 1, std::strlen(text), f); std::fclose(f); }
}

static bool file_exists(const std::string &path) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (f) std::fclose(f);
    return f != nullptr;
}

static std::string g_inc_dir;
static int g_inc_reads = 0;

static char *inc_read(const char *path, size_t *len, void *) {
    ++g_inc_reads;
    std::string full = g_inc_dir + "/" + path;
    FILE *f = std::fopen(full.c_str(), "rb");
    if (!f) return nullptr;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    char *out = (char *)std::malloc((size_t)n + 1);
    size_t got = n > 0 ? std::fread(out, 1, (size_t)n, f) : 0;
    std::fclose(f);
    out[got] = 0;
    *len = got;
    return out;
}

static void inc_release(char *data, void *) { std::free(data); }

static double js_num(dai_script *s, const char *code, double fallback) {
    char err[512] = { 0 };
    std::string full = std::string("state.__probe = (") + code + ");";
    if (dai_script_eval(s, full.c_str(), "probe", err, sizeof(err)) != DAI_OK) {
        std::printf("  probe '%s' threw: %s\n", code, err);
        return fallback;
    }
    return dai_script_get_number(s, "__probe", fallback);
}

static std::string js_str(dai_script *s, const char *code) {
    char err[512] = { 0 };
    std::string full = std::string("state.__probe = String(") + code + ");";
    if (dai_script_eval(s, full.c_str(), "probe", err, sizeof(err)) != DAI_OK) return "<threw>";
    char out[512] = { 0 };
    dai_script_get_string(s, "__probe", out, sizeof(out));
    return out;
}

static void test_include(const std::string &dir) {
    std::printf("include\n");
    char err[512] = { 0 };
    dai_script *s = dai_script_create(err, sizeof(err));
    CHECK(s != nullptr, "script creation failed: %s", err);
    if (!s) return;
    CHECK(js_num(s, "typeof include === 'undefined' ? 1 : 0", -1) == 1.0,
          "include existed before anything bound it");

    g_inc_dir = dir + "/dai_inc_test";
#ifdef _WIN32
    _mkdir(g_inc_dir.c_str());
    _mkdir((g_inc_dir + "/sub").c_str());
#else
    mkdir(g_inc_dir.c_str(), 0755);
    mkdir((g_inc_dir + "/sub").c_str(), 0755);
#endif
    write_file(g_inc_dir + "/inc_a.js",
               "var runs = (typeof runs === 'number' ? runs : 0) + 1;\n"
               "function helperA() { return 41; }\n"
               "let sharedLet = 7;\n"
               "const SHARED_CONST = 'k';\n");
    write_file(g_inc_dir + "/sub/inc_b.js", "include('inc_a.js'); var fromB = helperA() + sharedLet;\n");
    write_file(g_inc_dir + "/inc_bad.js", "var ok = 1;\nfunction ( {\n");
    write_file(g_inc_dir + "/inc_throw.js", "throw new Error('top level boom');\n");

    dai_script_include_host ih{};
    ih.read = inc_read;
    ih.release = inc_release;
    dai_script_bind_include(s, &ih);

    g_inc_reads = 0;
    CHECK(js_num(s, "include('inc_a.js') ? 1 : 0", -1) == 1.0, "include did not return true");
    CHECK(js_num(s, "include('inc_a.js') ? 1 : 0", -1) == 1.0, "a second include did not return true");
    CHECK(js_num(s, "runs", -1) == 1.0, "the included file ran %.0f times, not once", js_num(s, "runs", -1));
    CHECK(g_inc_reads == 1, "the host was asked %d times for a file already included", g_inc_reads);
    CHECK(js_num(s, "helperA() + 1", -1) == 42.0, "a function from the included file is not global");
    CHECK(js_num(s, "sharedLet", -1) == 7.0, "a top level let from the included file is not shared");
    CHECK(js_str(s, "SHARED_CONST") == "k", "a top level const from the included file is not shared");
    CHECK(js_num(s, "include('sub/inc_b.js') ? fromB : -1", -1) == 48.0,
          "a nested include did not see the globals of the first");
    CHECK(js_num(s, "runs", -1) == 1.0, "a nested include of a known file ran it again");

    const char *bad[] = { "/etc/passwd", "../x.js", "a/../b.js", "..", "a\\\\b.js", "", "C:/x.js" };
    for (const char *b : bad) {
        std::string code = std::string("(function(){ try { include('") + b +
                           "'); return 'none'; } catch (e) { return e.message; } })()";
        std::string msg = js_str(s, code.c_str());
        CHECK(msg == "include: bad path", "include('%s') answered '%s'", b, msg.c_str());
    }
    CHECK(js_str(s, "(function(){ try { include(5); return 'none'; } catch (e) { return e.message; } })()")
          == "include: bad path", "a non string path did not throw");

    std::string missing = js_str(s,
        "(function(){ try { include('nope_missing.js'); return 'none'; }"
        " catch (e) { return (e instanceof Error ? 'E:' : '') + e.message; } })()");
    CHECK(missing.rfind("E:", 0) == 0 && missing.find("nope_missing.js") != std::string::npos,
          "a missing file answered '%s'", missing.c_str());

    std::string syn = js_str(s,
        "(function(){ try { include('inc_bad.js'); return 'none'; }"
        " catch (e) { return (e instanceof Error ? 'E:' : '') + e.message; } })()");
    CHECK(syn.rfind("E:", 0) == 0 && syn.find("inc_bad.js") != std::string::npos,
          "a syntax error answered '%s'", syn.c_str());
    std::string syn2 = js_str(s,
        "(function(){ try { include('inc_bad.js'); return 'none'; } catch (e) { return e.message; } })()");
    CHECK(syn2 != "none", "a file that failed once counted as included the second time");

    std::string thr = js_str(s,
        "(function(){ try { include('inc_throw.js'); return 'none'; } catch (e) { return e.message; } })()");
    CHECK(thr.find("inc_throw.js") != std::string::npos && thr.find("top level boom") != std::string::npos,
          "a throwing file answered '%s'", thr.c_str());

    std::printf("  missing: %s\n  syntax: %s\n", missing.c_str(), syn.c_str());
    std::remove((g_inc_dir + "/inc_a.js").c_str());
    std::remove((g_inc_dir + "/sub/inc_b.js").c_str());
    std::remove((g_inc_dir + "/inc_bad.js").c_str());
    std::remove((g_inc_dir + "/inc_throw.js").c_str());
#ifndef _WIN32
    rmdir((g_inc_dir + "/sub").c_str());
    rmdir(g_inc_dir.c_str());
#endif
    dai_script_destroy(s);
}

static void test_store(const std::string &dir) {
    std::printf("store\n");
    char err[512] = { 0 };
    dai_script *s = dai_script_create(err, sizeof(err));
    CHECK(s != nullptr, "script creation failed: %s", err);
    if (!s) return;
    CHECK(js_num(s, "typeof store === 'undefined' ? 1 : 0", -1) == 1.0,
          "store existed before anything bound it");

    std::string root = dir + "/dai_store_test";
    dai_store_dir sd;
    sd.dir = root + "/saves";
    const char *keys[] = { "slot_1", "big" };
    for (const char *k : keys) {
        std::remove((sd.dir + "/" + k + ".sav").c_str());
        std::remove((sd.dir + "/" + k + ".tmp").c_str());
    }
#ifndef _WIN32
    rmdir(sd.dir.c_str());
    rmdir(root.c_str());
#endif
    dai_script_store_host sh = dai_store_dir_host(&sd);
    dai_script_bind_store(s, &sh);

    CHECK(js_num(s, "store.get('slot_1') === null ? 1 : 0", -1) == 1.0, "an absent key did not answer null");
    CHECK(js_num(s, "store.remove('slot_1') ? 1 : 0", -1) == 0.0, "removing an absent key answered true");
    CHECK(js_num(s, "store.set('slot_1', 'hello') ? 1 : 0", -1) == 1.0, "set answered false");
    CHECK(file_exists(sd.dir + "/slot_1.sav"), "the save directory or file was not created on first write");
    CHECK(!file_exists(sd.dir + "/slot_1.tmp"), "the atomic write left a .tmp file behind");
    CHECK(js_str(s, "store.get('slot_1')") == "hello", "get did not return what set wrote");
    CHECK(js_num(s, "store.set('slot_1', JSON.stringify({m: 120, t: [1, 2]})) ? 1 : 0", -1) == 1.0,
          "overwriting answered false");
    CHECK(js_num(s, "JSON.parse(store.get('slot_1')).t[1]", -1) == 2.0, "the overwritten value did not round trip");
    CHECK(!file_exists(sd.dir + "/slot_1.tmp"), "overwriting left a .tmp file behind");
    CHECK(js_num(s, "store.set('slot_1', '\\u00e9t\\u00e9') ? store.get('slot_1').length : -1", -1) == 3.0,
          "a non ASCII value did not round trip");
    CHECK(js_num(s, "store.set('slot_1', '') ? store.get('slot_1').length : -1", -1) == 0.0,
          "an empty value did not round trip as an empty string");
    CHECK(js_num(s, "store.remove('slot_1') ? 1 : 0", -1) == 1.0, "remove answered false");
    CHECK(js_num(s, "store.get('slot_1') === null ? 1 : 0", -1) == 1.0, "a removed key still answered");
    CHECK(!file_exists(sd.dir + "/slot_1.sav"), "remove left the file behind");

    CHECK(js_num(s, "store.set('big', 'x'.repeat(256 * 1024)) ? store.get('big').length : -1", -1) == 262144.0,
          "a 256 KiB value did not round trip");
    CHECK(js_num(s, "store.set('big', 'y'.repeat(256 * 1024 + 1)) ? 1 : 0", -1) == 0.0,
          "a value over 256 KiB was accepted");
    CHECK(js_num(s, "store.get('big').charAt(0) === 'x' ? 1 : 0", -1) == 1.0,
          "a refused write damaged the previous value");
    CHECK(js_num(s, "store.set('" "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUV" "', 'k') ? 1 : 0", -1) == 1.0,
          "a 48 character key was refused");
    std::remove((sd.dir + "/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUV.sav").c_str());
    std::remove((sd.dir + "/big.sav").c_str());

    const char *bad[] = { "'a b'", "''", "'x'.repeat(49)", "'../x'", "'a/b'", "'a.sav'", "12", "null" };
    for (const char *b : bad) {
        std::string code = std::string("(function(){ var r = []; ['get','set','remove'].forEach(function(f){"
                           " try { store[f](") + b + ", 'v'); r.push('none'); } catch (e) { r.push(e.message); } });"
                           " return r.join('|'); })()";
        std::string msg = js_str(s, code.c_str());
        CHECK(msg == "store: bad key|store: bad key|store: bad key", "key %s answered '%s'", b, msg.c_str());
    }

    dai_store_dir nowhere;
    dai_script_store_host nh = dai_store_dir_host(&nowhere);
    CHECK(nh.write("k", "v", 1, nh.user) == 0, "a store with no directory accepted a write");
    CHECK(nh.read("k", err, sizeof(err), nh.user) == -1, "a store with no directory answered a read");
#ifndef _WIN32
    rmdir(sd.dir.c_str());
    rmdir(root.c_str());
#endif
    dai_script_destroy(s);
}

static double gw_width(const char *t, double size, void *user) {
    ++*(int *)user;
    return std::strlen(t) * size * 0.5;
}

static void test_gui_text_width() {
    char err[512] = { 0 };
    dai_script *s = dai_script_create(err, sizeof(err));
    CHECK(s != nullptr, "script creation failed: %s", err);
    if (!s) return;
    CHECK(js_num(s, "typeof gui === 'undefined' ? 1 : 0", -1) == 1.0, "gui exists before it is bound");
    int calls = 0;
    dai_script_gui_host est{};
    dai_script_bind_gui(s, &est);
    CHECK(js_num(s, "gui.textWidth('abcd', 10)", -1) == 24.0, "the estimate for four glyphs at 10 px was not 24");
    CHECK(js_num(s, "gui.textWidth('\u00e9t\u00e9', 10)", -1) == 18.0, "the estimate counted bytes, not glyphs");
    CHECK(js_num(s, "gui.textWidth('', 10)", -1) == 0.0, "an empty string has a width");
    CHECK(js_num(s, "gui.textWidth()", -1) == 0.0, "no argument did not answer 0");
    dai_script_gui_host host{};
    host.text_width = gw_width;
    host.user = &calls;
    dai_script_bind_gui(s, &host);
    CHECK(js_num(s, "gui.textWidth('abcd', 20)", -1) == 40.0, "the host's measure was not used");
    CHECK(js_num(s, "gui.textWidth('ab')", -1) == 24.0, "the default size is not 24");
    CHECK(calls == 2, "the host was asked %d times, not twice", calls);
    dai_script_destroy(s);
}

int main(int argc, char **argv) {
    std::string dir = argc > 1 ? argv[1] : "/tmp";
    char err[512] = {0};

    dai_font *font = dai_font_load("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 18.0f,
                                   nullptr, 0, err, sizeof(err));
    CHECK(font != nullptr, "font load failed: %s", err);
    if (!font) return 1;
    dai_ui *ui = dai_ui_create(font, 0);

    dai_script *s = dai_script_create(err, sizeof(err));
    CHECK(s != nullptr, "script runtime creation failed: %s", err);
    if (!s) return 1;
    dai_script_bind_ui(s, ui);
    std::printf("scripted ui\n");

    // ---- 1. plain evaluation and host values
    CHECK(dai_script_eval(s, "var answer = 6 * 7;", "test", err, sizeof(err)) == DAI_OK,
          "evaluating trivial code failed: %s", err);
    dai_script_set_number(s, "fps", 59.94);
    CHECK(dai_script_eval(s, "state.doubled = state.fps * 2;", "test", err, sizeof(err)) == DAI_OK,
          "reading a host value failed: %s", err);
    double back = dai_script_get_number(s, "doubled", -1.0);
    CHECK(back > 119.8 && back < 120.0, "host <-> script number round trip gave %.3f", back);

    // ---- 2. a script draws UI
    const char *draw_script = R"JS(
        function draw() {
            ui.panel(10, 10, 260, 200, "Scripted");
            ui.label("fps: " + state.fps.toFixed(1));
            ui.separator();
            if (ui.button("Reload")) state.clicked = 1;
            state.volume = ui.slider("Volume", state.volume, 0, 1);
            ui.progress(0.5, "half");
            ui.panelEnd();
        }
    )JS";
    dai_script_set_number(s, "volume", 0.5);
    CHECK(dai_script_eval(s, draw_script, "draw.js", err, sizeof(err)) == DAI_OK,
          "loading the draw script failed: %s", err);

    dai_ui_input in{};
    dai_ui_begin(ui, 800, 600, &in);
    CHECK(dai_script_call(s, "draw", err, sizeof(err)) == DAI_OK, "calling draw() failed: %s", err);
    dai_ui_end(ui);
    uint32_t v = verts(ui);
    std::printf("  script produced %u vertices\n", v);
    CHECK(v > 200, "the scripted UI only made %u vertices", v);

    // ---- 3. hot reload: change the file, reload, see the change
    std::string path = dir + "/ui_script.js";
    write_file(path, "function draw() { ui.panel(0,0,100,60,null); ui.label('one'); ui.panelEnd(); }");
    CHECK(dai_script_load(s, path.c_str(), err, sizeof(err)) == DAI_OK, "loading from file failed: %s", err);
    dai_ui_begin(ui, 800, 600, &in);
    dai_script_call(s, "draw", err, sizeof(err));
    dai_ui_end(ui);
    uint32_t before = verts(ui);

    write_file(path, "function draw() { ui.panel(0,0,300,300,'more');"
                     " for (var i = 0; i < 8; i++) ui.label('line ' + i); ui.panelEnd(); }");
    CHECK(dai_script_reload(s, err, sizeof(err)) == DAI_OK, "hot reload failed: %s", err);
    dai_ui_begin(ui, 800, 600, &in);
    dai_script_call(s, "draw", err, sizeof(err));
    dai_ui_end(ui);
    uint32_t after = verts(ui);
    std::printf("  before reload %u vertices, after %u\n", before, after);
    CHECK(after > before * 2, "hot reload did not change the UI (%u -> %u)", before, after);

    // ---- 4. a broken script must not take the frame down
    uint32_t errors_before = dai_script_error_count(s);
    CHECK(dai_script_eval(s, "this is not javascript", "bad", err, sizeof(err)) != DAI_OK,
          "a syntax error was accepted");
    CHECK(dai_script_error_count(s) == errors_before + 1, "the error was not counted");
    CHECK(err[0] != 0, "no error message was produced");

    dai_script_eval(s, "function boom() { null.x = 1; }", "boom", err, sizeof(err));
    CHECK(dai_script_call(s, "boom", err, sizeof(err)) != DAI_OK, "a throwing function reported success");
    CHECK(dai_script_error_count(s) == errors_before + 2, "the runtime error was not counted");

    // and the runtime still works afterwards
    dai_ui_begin(ui, 800, 600, &in);
    CHECK(dai_script_call(s, "draw", err, sizeof(err)) == DAI_OK,
          "the runtime broke after an error: %s", err);
    dai_ui_end(ui);
    CHECK(verts(ui) > 100, "drawing stopped working after a script error");

    // ---- 5. calling something that is not a function is reported, not fatal
    CHECK(dai_script_call(s, "nope", err, sizeof(err)) == DAI_ERR_NOT_FOUND,
          "calling a missing function did not report NOT_FOUND");

    // ---- 6. the `editor` binding: what a TOOL may do and a behaviour may not
    //
    // The Jarvis bridge drives modelling through this and nothing else (see
    // include/dai_bridge_host.inl), so the surface is checked here rather than
    // only through the socket: a fake host records what the script asked for,
    // and the checks are that the right call arrived with the right arguments.
    // Every value below is one a script wrote - none of them is set by the
    // fixture, or the test would be agreeing with itself.
    {
        static struct FakeEditor {
            int added = 0, removed = 0, begun = 0, committed = 0, undone = 0, redone = 0;
            int saved = 0, selected = 0, shot = 0, material_set = 0;
            std::string last_name, last_label, last_path, last_material;
            double last_parent = -1, last_removed = -1, last_selected = -1;
            double eye[3] = { 0, 0, 0 }, target[3] = { 0, 0, 0 }, fov = 0;
            double next_id = 100;
        } fake;

        dai_script_editor_host eh{};
        eh.add = [](const char *name, double parent, void *) -> double {
            ++fake.added; fake.last_name = name ? name : ""; fake.last_parent = parent;
            return fake.next_id++;
        };
        eh.remove = [](double id, void *) -> int { ++fake.removed; fake.last_removed = id; return 1; };
        eh.begin = [](const char *label, void *) { ++fake.begun; fake.last_label = label ? label : ""; };
        eh.commit = [](void *) { ++fake.committed; };
        eh.undo = [](void *) -> int { ++fake.undone; return 1; };
        eh.redo = [](void *) -> int { ++fake.redone; return 0; };
        eh.count = [](void *) -> double { return 7.0; };
        eh.at = [](double index, void *) -> double { return 200.0 + index; };
        eh.save = [](const char *path, void *) -> int {
            ++fake.saved; fake.last_path = path ? path : ""; return 1;
        };
        eh.select = [](double id, void *) { ++fake.selected; fake.last_selected = id; };
        eh.camera = [](const double *eye, const double *target, double fov, void *) {
            for (int i = 0; i < 3; ++i) { fake.eye[i] = eye[i]; fake.target[i] = target[i]; }
            fake.fov = fov;
        };
        eh.shot = [](const char *path, void *) -> int { ++fake.shot; return 1; };
        eh.set_material = [](double, const char *path, void *) -> int {
            ++fake.material_set; fake.last_material = path ? path : ""; return 1;
        };
        eh.get_material = [](double, void *) -> const char * { return "materials/rost.daimat"; };

        // Before the binding exists, `editor` must not: a game that never
        // called bind must not be able to delete its own scene from a script.
        CHECK(dai_script_eval(s, "state.hasEditor = (typeof editor === 'undefined') ? 0 : 1;",
                              "editor", err, sizeof(err)) == DAI_OK, "probing editor failed: %s", err);
        CHECK(dai_script_get_number(s, "hasEditor", -1.0) == 0.0,
              "the `editor` global existed before anything bound it");

        dai_script_bind_editor(s, &eh);

        CHECK(dai_script_eval(s,
              "editor.begin('build a room');"
              "state.made = editor.add('Wall', 3);"
              "editor.setMaterial(state.made, 'materials/raufaser.daimat');"
              "state.mat = editor.getMaterial(state.made);"
              "editor.select(state.made);"
              "editor.camera([1,2,3],[4,5,6],52);"
              "editor.commit();"
              "state.count = editor.count();"
              "state.third = editor.at(2);"
              "state.undone = editor.undo() ? 1 : 0;"
              "state.redone = editor.redo() ? 1 : 0;"
              "state.savedOk = editor.save('scenes/room.daiscene') ? 1 : 0;"
              "state.shotOk = editor.shot('/tmp/x.png') ? 1 : 0;"
              "editor.remove(state.made);",
              "editor", err, sizeof(err)) == DAI_OK, "the editor script failed: %s", err);

        CHECK(fake.added == 1, "add was called %d times, not once", fake.added);
        CHECK(fake.last_name == "Wall", "the node was called '%s'", fake.last_name.c_str());
        CHECK(fake.last_parent == 3.0, "the parent arrived as %.1f, not 3", fake.last_parent);
        CHECK(dai_script_get_number(s, "made", -1.0) == 100.0,
              "add did not answer the host's id");
        CHECK(fake.begun == 1 && fake.committed == 1,
              "the undo bracket was begun %d and committed %d times", fake.begun, fake.committed);
        CHECK(fake.last_label == "build a room", "the undo step is called '%s'", fake.last_label.c_str());
        CHECK(fake.material_set == 1 && fake.last_material == "materials/raufaser.daimat",
              "setMaterial got '%s'", fake.last_material.c_str());
        char mat[64] = { 0 };
        dai_script_get_string(s, "mat", mat, sizeof(mat));
        CHECK(std::strcmp(mat, "materials/rost.daimat") == 0,
              "getMaterial answered '%s'", mat);
        CHECK(fake.selected == 1 && fake.last_selected == 100.0,
              "select got node %.0f", fake.last_selected);
        CHECK(fake.eye[0] == 1.0 && fake.eye[1] == 2.0 && fake.eye[2] == 3.0,
              "the camera's eye arrived as %.1f %.1f %.1f", fake.eye[0], fake.eye[1], fake.eye[2]);
        CHECK(fake.target[0] == 4.0 && fake.target[1] == 5.0 && fake.target[2] == 6.0,
              "the camera's target arrived as %.1f %.1f %.1f",
              fake.target[0], fake.target[1], fake.target[2]);
        CHECK(fake.fov == 52.0, "the fov arrived as %.1f", fake.fov);
        CHECK(dai_script_get_number(s, "count", -1.0) == 7.0, "count did not come through");
        CHECK(dai_script_get_number(s, "third", -1.0) == 202.0, "at(2) did not come through");
        CHECK(dai_script_get_number(s, "undone", -1.0) == 1.0, "undo answered false");
        CHECK(dai_script_get_number(s, "redone", -1.0) == 0.0,
              "redo answered true although the host said there was nothing to redo");
        CHECK(fake.undone == 1 && fake.redone == 1, "undo/redo were not called once each");
        CHECK(fake.saved == 1 && fake.last_path == "scenes/room.daiscene",
              "save got '%s'", fake.last_path.c_str());
        CHECK(fake.shot == 1, "shot was not taken");
        CHECK(fake.removed == 1 && fake.last_removed == 100.0,
              "remove got node %.0f", fake.last_removed);

        // A tool script that throws must not take the editor down either.
        CHECK(dai_script_eval(s, "editor.add()", "editor", err, sizeof(err)) == DAI_OK,
              "editor.add() with no name threw: %s", err);
        CHECK(fake.added == 1, "add ran with no name at all");
    }

    dai_script_destroy(s);
    test_include(dir);
    test_store(dir);
    test_gui_text_width();
    dai_ui_destroy(ui);
    dai_font_free(font);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
