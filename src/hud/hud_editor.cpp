// The HUD inside somebody else's dai_ui (the editor): same layout and painting as in the game,
// with rectangles to select, drag and click.
#include "hud_internal.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {

struct Rect { dai_node node; int kind; bool editable; float x, y, w, h; };

struct Editor {
    dai_hud_image_fn image = nullptr;
    dai_hud_texture_fn texture = nullptr;
    void *image_user = nullptr, *texture_user = nullptr;
    std::unique_ptr<daiui::Context> context;
    std::vector<Rect> rects, previous;
    std::vector<dai_node> clicks;
    std::vector<daiui::Action> inbox;       // for the behaviours
    bool committed = false, frame_open = false, editable = false, interactive = false;

    daiui::Context &ui() {
        if (context) return *context;
        daiui::Host host;
        host.image = [this](const std::string &path) {
            daiui::Image out;
            if (image) out.texture = image(path.c_str(), &out.width, &out.height, image_user);
            return out;
        };
        host.texture = [this](const uint8_t *rgba, uint32_t w, uint32_t h) {
            return texture ? texture(rgba, w, h, texture_user) : 0u;
        };
        context.reset(new daiui::Context(std::move(host)));
        return *context;
    }
};

Editor &editor() {
    static Editor e;
    return e;
}

// "hud:<node>:<part>"
dai_node node_of(const std::string &id) { return (dai_node)std::strtoull(id.c_str() + 4, nullptr, 10); }

void operate(daiui::Context &context, dai_ui *ui, const char *screen, float x, float y) {
    float mx = 0, my = 0;
    int down = 0, pressed = 0;
    dai_ui_mouse(ui, &mx, &my, &down, &pressed);
    daiui::Input input;
    input.has_pointer = true;
    input.x = mx - x;
    input.y = my - y;
    input.down = down != 0;
    for (const daiui::Action &a : context.input(screen, input)) {
        if (a.id.compare(0, 4, "hud:") != 0) editor().inbox.push_back(a);
        else if (a.kind == "click") editor().clicks.push_back(node_of(a.id));
    }
}

}  // namespace

void dai_hud_images(dai_hud_image_fn fn, void *user) {
    editor().image = fn;
    editor().image_user = user;
}

void dai_hud_textures(dai_hud_texture_fn fn, void *user) {
    editor().texture = fn;
    editor().texture_user = user;
}

void dai_hud_editable(int on) { editor().editable = on != 0; }
void dai_hud_interactive(int on) { editor().interactive = on != 0; }
void dai_hud_frame(void) {
    editor().frame_open = false;
    editor().committed = false;
}

dai_script_ui_host dai_hud_script_host() {
    dai_script_ui_host host;
    host.context = &editor().ui();
    host.inbox = &editor().inbox;
    return host;
}

void dai_hud_script_reset() {
    editor().inbox.clear();
    if (editor().context) editor().context->clear();
}

void dai_hud_draw(dai_ui *ui, dai_doc *doc, float x, float y, float w, float h, dai_hud_resolve_fn resolve,
                  void *user) {
    Editor &e = editor();
    if (!ui || !doc || w <= 0 || h <= 0) return;
    if (!e.frame_open) {
        e.previous.swap(e.rects);
        e.rects.clear();
        e.frame_open = true;
    }
    daiui::Context &context = e.ui();
    const char *screen = "";
    context.set_view(screen, w, h);
    // once per frame: a second commit would drop what the behaviours declared
    if (!e.committed) {
        dai_hud_declare(context, doc, DAI_INVALID_NODE, screen, resolve, user);
        context.commit(1.0 / 60);
        e.committed = true;
    }
    if (e.interactive) {
        e.inbox.clear();
        operate(context, ui, screen, x, y);
    }
    for (const daiui::Batch &b : context.paint(screen))
        dai_ui_triangles(ui, b.texture, b.vertices.data(), (uint32_t)b.vertices.size(), x, y);
    for (const daiui::Element &el : context.dump())
        if (el.id.compare(0, 4, "hud:") == 0)
            e.rects.push_back({ node_of(el.id), el.id.compare(el.id.size() - 5, 5, "image") == 0 ? 0 : 1,
                                e.editable, el.rect.x + x, el.rect.y + y, el.rect.w, el.rect.h });
}

// Uses the previous frame's rectangles (this one's are still being built when input is read),
// backwards: a later node draws over an earlier one.
int dai_hud_pick(float mx, float my, dai_node *out) {
    const std::vector<Rect> &rects = editor().previous;
    for (size_t i = rects.size(); i-- > 0;) {
        const Rect &r = rects[i];
        if (!r.editable || mx < r.x - 2 || mx >= r.x + r.w + 2 || my < r.y - 2 || my >= r.y + r.h + 2) continue;
        if (out) *out = r.node;
        return 1;
    }
    return 0;
}

int dai_hud_rect_nth(dai_node n, int index, int *kind, float *x, float *y, float *w, float *h) {
    int seen = 0;
    for (const Rect &r : editor().previous) {
        if (r.node != n || !r.editable || seen++ != index) continue;
        if (kind) *kind = r.kind;
        if (x) *x = r.x;
        if (y) *y = r.y;
        if (w) *w = r.w;
        if (h) *h = r.h;
        return 1;
    }
    return 0;
}

int dai_hud_rect_of(dai_node n, float *x, float *y, float *w, float *h) {
    return dai_hud_rect_nth(n, 0, nullptr, x, y, w, h);
}

uint32_t dai_hud_take_clicks(dai_node *out, uint32_t max) {
    std::vector<dai_node> &clicks = editor().clicks;
    const uint32_t n = std::min((uint32_t)clicks.size(), max);
    for (uint32_t i = 0; out && i < n; ++i) out[i] = clicks[i];
    clicks.clear();
    return n;
}
