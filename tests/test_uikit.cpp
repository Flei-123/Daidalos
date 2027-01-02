// The UI core without script, renderer or window: layout, focus, actions, style and dump.
#include "dai_uikit.h"

#include <cstdio>
#include <string>

using namespace daiui;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...)                                                                    \
    do {                                                                                    \
        if (cond) ++g_pass;                                                                 \
        else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

static Node node(const char *type, const char *id, const char *text = "") {
    Node n;
    n.type = type;
    if (*id) n.set("id", id);
    if (*text) n.set("text", text);
    return n;
}

static Node menu(double volume) {
    Node root = node("column", "pause");
    root.set("anchor", "center").set("class", "panel");
    root.children.push_back(node("text", "title", "Paused"));
    Node resume = node("button", "resume", "Resume");
    resume.set("autofocus", true);
    root.children.push_back(resume);
    Node slider = node("slider", "volume", "Volume");
    slider.set("min", 0.0).set("max", 1.0).set("step", 0.1).set("value", volume);
    root.children.push_back(slider);
    Node quit = node("button", "quit", "Quit");
    quit.set("disabled", true);
    root.children.push_back(quit);
    root.children.push_back(node("toggle", "full", "Full screen"));
    return root;
}

static const Element *find(const std::vector<Element> &all, const std::string &id) {
    for (const Element &e : all)
        if (e.id == id) return &e;
    return nullptr;
}

static void frame(Context &ui, const Node &root) {
    std::string error;
    CHECK(ui.declare(root, "", &error), "declare: %s", error.c_str());
    ui.commit(1.0);
}

static void test_layout() {
    for (const auto &size : { std::make_pair(1280, 720), std::make_pair(3840, 2160), std::make_pair(3440, 1440) }) {
        Context ui{ Host{} };
        ui.set_view("", (float)size.first, (float)size.second);
        frame(ui, menu(0.5));
        const std::vector<Element> all = ui.dump();
        const Element *resume = find(all, "resume"), *volume = find(all, "volume"), *panel = find(all, "title");
        CHECK(resume && volume && panel, "elements missing at %d", size.first);
        if (!resume || !volume) continue;
        CHECK(resume->rect.y + resume->rect.h <= volume->rect.y, "rows overlap at %d", size.first);
        const float middle = resume->rect.x + resume->rect.w * 0.5f;
        CHECK(middle > size.first * 0.45f && middle < size.first * 0.55f, "not centred: %f of %d", middle, size.first);
        CHECK(resume->rect.w == volume->rect.w, "rows not stretched: %f %f", resume->rect.w, volume->rect.w);
        for (const Element &e : all) CHECK(!e.clipped && e.visible, "%s clipped at %d", e.id.c_str(), size.first);
        CHECK(resume->focused, "autofocus");
        CHECK(!ui.paint("").empty(), "nothing painted");
    }
}

// A scene change starts the UI anew. Its font atlases must not be built again: tens of ms each.
static void test_start_over() {
    int atlases = 0;
    Host host;
    host.texture = [&atlases](const uint8_t *, uint32_t, uint32_t) { return (uint32_t)++atlases; };
    Context ui{ host };
    ui.set_view("", 1920, 1080);
    frame(ui, menu(0.5));
    ui.paint("");
    const int first = atlases;
    ui.start_over();
    CHECK(ui.dump().empty(), "elements survive a start over");
    ui.set_view("", 1920, 1080);
    frame(ui, menu(0.5));
    CHECK(!ui.paint("").empty(), "nothing painted after a start over");
    CHECK(atlases == first, "%d font atlases were built again", atlases - first);
}

static void test_input() {
    Context ui{ Host{} };
    ui.set_view("", 1920, 1080);
    frame(ui, menu(0.5));
    Input down;
    down.down_key = true;
    ui.input("", down);
    CHECK(ui.focused("") == "volume", "down goes to the slider, got %s", ui.focused("").c_str());
    Input right;
    right.right = true;
    std::vector<Action> actions = ui.input("", right);
    CHECK(actions.size() == 1 && actions[0].kind == "change" && actions[0].value.number == 0.6, "slider step");
    ui.input("", down);
    CHECK(ui.focused("") == "full", "a disabled button is passed over, got %s", ui.focused("").c_str());
    ui.input("", down);
    CHECK(ui.focused("") == "resume", "wraps around, got %s", ui.focused("").c_str());
    Input accept;
    accept.accept = true;
    actions = ui.input("", accept);
    CHECK(actions.size() == 1 && actions[0].kind == "click" && actions[0].id == "resume" &&
          actions[0].layer == "pause", "accept clicks");

    const std::vector<Element> all = ui.dump();
    const Element *full = find(all, "full");
    Input pointer;
    pointer.has_pointer = true;
    pointer.x = full->rect.x + 20;
    pointer.y = full->rect.y + full->rect.h * 0.5f;
    pointer.down = true;
    ui.input("", pointer);
    CHECK(ui.focused("") == "full", "pointer focuses");
    pointer.down = false;
    actions = ui.input("", pointer);
    CHECK(actions.size() == 1 && actions[0].value.boolean, "release over a toggle flips it");

    Action action;
    std::string error;
    CHECK(!ui.click("quit", &action, &error) && error.find("disabled") != std::string::npos, "%s", error.c_str());
    CHECK(!ui.click("nothing", &action, &error), "unknown id");
    CHECK(ui.click("resume", &action, &error), "%s", error.c_str());
}

static void test_modal_and_focus() {
    Context ui{ Host{} };
    ui.set_view("", 1920, 1080);
    Node base = node("column", "base");
    base.children.push_back(node("button", "one", "One"));
    base.children.push_back(node("button", "two", "Two"));
    frame(ui, base);
    ui.focus("two");
    Node dialog = node("column", "dialog");
    dialog.set("modal", true).set("anchor", "top-left");
    dialog.children.push_back(node("button", "ok", "OK, understood"));
    std::string error;
    ui.declare(base, "", &error);
    ui.declare(dialog, "", &error);
    ui.commit(1.0);
    CHECK(ui.focused("") == "ok", "a dialog takes the focus");
    Action action;
    CHECK(!ui.click("one", &action, &error) && error.find("covered") != std::string::npos, "%s", error.c_str());
    Input cancel;
    cancel.cancel = true;
    const std::vector<Action> actions = ui.input("", cancel);
    CHECK(actions.size() == 1 && actions[0].kind == "cancel" && actions[0].id == "dialog", "cancel");
    frame(ui, base);
    CHECK(ui.focused("") == "two", "focus comes back, got %s", ui.focused("").c_str());
}

static void test_errors_and_style() {
    Context ui{ Host{} };
    std::string error;
    Node twice = node("column", "root");
    twice.children.push_back(node("button", "a", "A"));
    twice.children.push_back(node("button", "a", "B"));
    CHECK(!ui.declare(twice, "", &error) && error.find("twice") != std::string::npos, "duplicate ids");
    Node unnamed = node("column", "root");
    unnamed.children.push_back(node("button", "", "A"));
    CHECK(!ui.declare(unnamed, "", &error), "a button needs an id");
    Node typo = node("column", "root");
    typo.set("colour", "#ffffff");
    CHECK(!ui.declare(typo, "", &error) && error.find("colour") != std::string::npos, "unknown property");
    CHECK(!ui.add_style(".a { color: #fff; }\n.b { nonsense: 1; }", &error) &&
          error.find("line 2") != std::string::npos, "%s", error.c_str());
    CHECK(ui.add_style(":root { --accent: #ff0000; } button { min-height: 100px; }", &error), "%s", error.c_str());
    Node root = node("column", "root");
    root.children.push_back(node("button", "tall", "A"));
    frame(ui, root);
    CHECK(find(ui.dump(), "tall")->rect.h >= 100, "a later rule wins");
    ui.settings().text_scale = 2;
    Node big = node("column", "root");
    big.children.push_back(node("text", "words", "Size"));
    const float before = [&] { ui.settings().text_scale = 1; frame(ui, big); return find(ui.dump(), "words")->rect.h; }();
    ui.settings().text_scale = 2;
    frame(ui, big);
    CHECK(find(ui.dump(), "words")->rect.h > before * 1.8f, "text size setting");
}

static void test_scroll_and_clip() {
    Context ui{ Host{} };
    ui.set_view("", 1920, 1080);
    Node root = node("column", "root");
    Node list = node("scroll", "list");
    list.set("height", 200.0);
    for (int i = 0; i < 10; ++i) list.children.push_back(node("button", ("row" + std::to_string(i)).c_str(), "Row"));
    root.children.push_back(list);
    Node narrow = node("text", "narrow", "Unbreakablewordthatisfartoolong");
    narrow.set("width", 50.0);
    root.children.push_back(narrow);
    frame(ui, root);
    CHECK(find(ui.dump(), "narrow")->clipped, "too long a word is reported");
    CHECK(!find(ui.dump(), "row9")->visible, "below the fold");
    ui.focus("row9");
    frame(ui, root);
    CHECK(find(ui.dump(), "row9")->visible, "the list follows the focus");
}

// The note is dark on paper only if its colour reaches the text inside it.
static void test_colour_is_inherited() {
    Context ui{ Host{} };
    ui.set_view("", 1920, 1080);
    Node paper = node("column", "paper");
    paper.set("class", "note");
    paper.children.push_back(node("text", "words", "Read me"));
    frame(ui, paper);
    bool ink = false;
    for (const Batch &batch : ui.paint(""))
        for (const dai_ui_vertex &v : batch.vertices) ink = ink || (v.color & 0x00FFFFFFu) == 0x0018232Au;   // #2a2318 as BGR, any fade
    CHECK(ink, "the text of a note is not drawn in the note's colour");
}

int main() {
    test_colour_is_inherited();
    test_layout();
    test_start_over();
    test_input();
    test_modal_and_focus();
    test_errors_and_style();
    test_scroll_and_clip();
    std::printf("uikit: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
