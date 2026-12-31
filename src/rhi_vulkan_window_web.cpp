// Daidalos - window backend for the browser: the canvas "#canvas", filling what the page
// gives it. dai_window_poll yields to the browser until its next frame (JSPI), so a host
// keeps its own `while (dai_window_poll(w))` loop.

#include "rhi_vulkan_present.hpp"
#include "webgpu/surface.hpp"

#include <emscripten.h>
#include <emscripten/html5.h>

#include <cstdio>
#include <deque>
#include <set>
#include <string>

namespace {

const char *const CANVAS = "#canvas";
const float WHEEL_NOTCH = 100.0f;       // pixels a browser scrolls for one notch

EM_ASYNC_JS(void, next_browser_frame, (), {
    await new Promise(resolve => requestAnimationFrame(resolve));
});

} // namespace

struct dai_window : Presenter {
    std::set<uint32_t> keys;
    std::deque<uint32_t> typed;
    float mouse_x = 0, mouse_y = 0;     // CSS pixels of the canvas
    int delta_x = 0, delta_y = 0;
    float wheel = 0;
    uint32_t buttons = 0;
    bool captured = false, double_clicked = false, open = true;
    bool wants_fullscreen = false;
};

namespace {

// KeyboardEvent.code names the physical key, as the keysyms of dai_key do for letters.
uint32_t keysym_of(const char *code) {
    const std::string c = code;
    if (c.size() == 4 && c.rfind("Key", 0) == 0) return (uint32_t)(c[3] - 'A' + 'a');
    if (c.size() == 6 && c.rfind("Digit", 0) == 0) return (uint32_t)c[5];
    static const struct { const char *code; uint32_t key; } NAMED[] = {
        { "Space", DAI_KEY_SPACE }, { "Escape", DAI_KEY_ESCAPE }, { "Tab", DAI_KEY_TAB }, { "Enter", DAI_KEY_RETURN },
        { "Backspace", DAI_KEY_BACKSPACE }, { "Delete", DAI_KEY_DELETE }, { "Home", DAI_KEY_HOME },
        { "End", DAI_KEY_END }, { "ArrowLeft", DAI_KEY_LEFT }, { "ArrowUp", DAI_KEY_UP },
        { "ArrowRight", DAI_KEY_RIGHT }, { "ArrowDown", DAI_KEY_DOWN }, { "F1", DAI_KEY_F1 }, { "F2", DAI_KEY_F2 },
        { "F3", DAI_KEY_F3 }, { "F4", DAI_KEY_F4 }, { "F5", DAI_KEY_F5 }, { "ShiftLeft", DAI_KEY_SHIFT_L },
        { "ShiftRight", DAI_KEY_SHIFT_R }, { "ControlLeft", DAI_KEY_CTRL_L }, { "ControlRight", DAI_KEY_CTRL_R },
        { "AltLeft", DAI_KEY_ALT_L }, { "AltRight", DAI_KEY_ALT_R },
    };
    for (const auto &n : NAMED)
        if (c == n.code) return n.key;
    return 0;
}

// The one code point of KeyboardEvent.key, or 0 for keys that are names ("Shift").
uint32_t character_of(const char *key) {
    const unsigned char *s = reinterpret_cast<const unsigned char *>(key);
    const int length = s[0] < 0x80 ? 1 : (s[0] >> 5) == 6 ? 2 : (s[0] >> 4) == 14 ? 3 : 4;
    if (!s[0] || s[length]) return 0;
    uint32_t point = length == 1 ? s[0] : s[0] & (0x7F >> length);
    for (int i = 1; i < length; ++i) point = (point << 6) | (s[i] & 0x3F);
    return point;
}

EM_BOOL on_key(int type, const EmscriptenKeyboardEvent *e, void *user) {
    dai_window *w = static_cast<dai_window *>(user);
    const uint32_t key = keysym_of(e->code);
    if (type == EMSCRIPTEN_EVENT_KEYUP) {
        w->keys.erase(key);
    } else {
        if (key) w->keys.insert(key);
        const uint32_t typed = e->ctrlKey || e->metaKey ? 0 : character_of(e->key);
        if (typed) w->typed.push_back(typed);
    }
    // the browser keeps its own shortcuts, a game takes everything else
    return e->ctrlKey || e->metaKey || key == DAI_KEY_F5 ? EM_FALSE : EM_TRUE;
}

EM_BOOL on_mouse(int type, const EmscriptenMouseEvent *e, void *user) {
    dai_window *w = static_cast<dai_window *>(user);
    w->mouse_x = (float)e->targetX;
    w->mouse_y = (float)e->targetY;
    w->delta_x += e->movementX;
    w->delta_y += e->movementY;
    const uint32_t bit = 1u << (e->button + 1);     // left 1, middle 2, right 3 as in the other backends
    if (type == EMSCRIPTEN_EVENT_MOUSEDOWN) w->buttons |= bit;
    if (type == EMSCRIPTEN_EVENT_MOUSEUP) w->buttons &= ~bit;
    if (type == EMSCRIPTEN_EVENT_DBLCLICK) w->double_clicked = true;
    // a browser locks the pointer only from a gesture: a click repeats the wish
    if (type == EMSCRIPTEN_EVENT_MOUSEDOWN && w->captured) emscripten_request_pointerlock(CANVAS, 0);
    return EM_TRUE;
}

EM_BOOL on_wheel(int, const EmscriptenWheelEvent *e, void *user) {
    static_cast<dai_window *>(user)->wheel -= (float)e->deltaY / WHEEL_NOTCH;
    return EM_TRUE;
}

// Keys released while another tab has the focus never report it.
EM_BOOL on_blur(int, const EmscriptenFocusEvent *, void *user) {
    dai_window *w = static_cast<dai_window *>(user);
    w->keys.clear();
    w->buttons = 0;
    return EM_FALSE;
}

void listen(dai_window *w, bool on) {
    void *const user = on ? w : nullptr;
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, user, EM_FALSE, on ? on_key : nullptr);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, user, EM_FALSE, on ? on_key : nullptr);
    emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, user, EM_FALSE, on ? on_blur : nullptr);
    emscripten_set_mousedown_callback(CANVAS, user, EM_FALSE, on ? on_mouse : nullptr);
    emscripten_set_mouseup_callback(CANVAS, user, EM_FALSE, on ? on_mouse : nullptr);
    emscripten_set_mousemove_callback(CANVAS, user, EM_FALSE, on ? on_mouse : nullptr);
    emscripten_set_dblclick_callback(CANVAS, user, EM_FALSE, on ? on_mouse : nullptr);
    emscripten_set_wheel_callback(CANVAS, user, EM_FALSE, on ? on_wheel : nullptr);
}

// The canvas' size in real pixels, which is what the swapchain is made in.
void canvas_pixels(uint32_t *width, uint32_t *height) {
    double w = 0, h = 0;
    emscripten_get_element_css_size(CANVAS, &w, &h);
    const double ratio = emscripten_get_device_pixel_ratio();
    *width = (uint32_t)(w * ratio + 0.5);
    *height = (uint32_t)(h * ratio + 0.5);
}

void follow_canvas(dai_window *w) {
    uint32_t width = 0, height = 0;
    canvas_pixels(&width, &height);
    if (!width || !height || (width == w->width && height == w->height)) return;
    w->width = width;
    w->height = height;
    emscripten_set_canvas_element_size(CANVAS, (int)width, (int)height);
    vk_presenter_rebuild(w);
}

} // namespace

extern "C" {

dai_window *dai_window_open(dai_renderer *r, const char *title, uint32_t width, uint32_t height,
                            char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_window * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    if (!r) return bail("no renderer");
    dai_window *w = new dai_window();
    w->r = r;
    canvas_pixels(&w->width, &w->height);
    if (!w->width || !w->height) {
        w->width = width ? width : r->width;
        w->height = height ? height : r->height;
    }
    emscripten_set_canvas_element_size(CANVAS, (int)w->width, (int)w->height);
    if (title) emscripten_set_window_title(title);
    w->vk_surface = daiweb::canvas_surface(CANVAS);
    if (!w->vk_surface) { delete w; return bail("the page has no canvas to draw on"); }
    if (const char *failed = vk_presenter_open(w)) { dai_window_close(w); return bail(failed); }
    listen(w, true);
    return w;
}

void dai_window_close(dai_window *w) {
    if (!w) return;
    listen(w, false);
    vk_presenter_close(w);
    delete w;
}

void dai_window_keep_open(dai_window *w) { if (w) w->open = true; }

int dai_window_poll(dai_window *w) {
    if (!w || !w->open) return 0;
    next_browser_frame();
    follow_canvas(w);
    return 1;
}

dai_result dai_window_present(dai_window *w) {
    return w && w->open ? vk_present(w) : DAI_ERR_STATE;
}

int dai_window_key_down(dai_window *w, uint32_t key) { return w && w->keys.count(key) ? 1 : 0; }

uint32_t dai_window_text(dai_window *w, uint32_t *out, uint32_t max) {
    uint32_t n = 0;
    while (w && out && n < max && !w->typed.empty()) {
        out[n++] = w->typed.front();
        w->typed.pop_front();
    }
    return n;
}

// In the frame's pixels, not the window's: the frame is stretched onto the canvas.
int dai_window_mouse(dai_window *w, int *x, int *y, uint32_t *buttons) {
    if (!w) return 0;
    const double ratio = emscripten_get_device_pixel_ratio();
    if (x) *x = (int)(w->mouse_x * ratio * w->r->width / (w->width ? w->width : 1));
    if (y) *y = (int)(w->mouse_y * ratio * w->r->height / (w->height ? w->height : 1));
    if (buttons) *buttons = w->buttons;
    return 1;
}

float dai_window_wheel(dai_window *w) {
    if (!w) return 0;
    const float turned = w->wheel;
    w->wheel = 0;
    return turned;
}

void dai_window_size(dai_window *w, uint32_t *width, uint32_t *height) {
    if (!w) return;
    if (width) *width = w->width;
    if (height) *height = w->height;
}

int dai_window_mouse_capture(dai_window *w, int on) {
    if (!w) return 0;
    w->captured = on != 0;
    w->delta_x = w->delta_y = 0;
    if (on) emscripten_request_pointerlock(CANVAS, 1);      // deferred until the next gesture if need be
    else emscripten_exit_pointerlock();
    return 1;
}

int dai_window_mouse_captured(dai_window *w) { return w && w->captured ? 1 : 0; }

void dai_window_mouse_delta(dai_window *w, int *dx, int *dy) {
    if (dx) *dx = w && w->captured ? w->delta_x : 0;
    if (dy) *dy = w && w->captured ? w->delta_y : 0;
    if (w) w->delta_x = w->delta_y = 0;
}

int dai_window_double_click(dai_window *w) {
    if (!w) return 0;
    const bool clicked = w->double_clicked;
    w->double_clicked = false;
    return clicked ? 1 : 0;
}

void dai_window_source_rect(dai_window *w, int x, int y, int width, int height) {
    if (!w) return;
    w->src_x = x; w->src_y = y; w->src_w = width; w->src_h = height;
}

void dai_window_fullscreen(dai_window *w, int on) {
    if (!w) return;
    const bool asked = w->wants_fullscreen;
    w->wants_fullscreen = on != 0;
    // Asked once: every queued request uses up a click of its own, and a second one would take
    // the click that was to hold the pointer.
    if (on && !asked) emscripten_request_fullscreen(CANVAS, 1);
    else if (!on) emscripten_exit_fullscreen();
}

float dai_window_dpi_scale(dai_window *) { return (float)emscripten_get_device_pixel_ratio(); }

// A page cannot place or resize its tab, read the clipboard without asking, or open a
// native file dialog: each says so with 0, as the contract of dai_render.h allows.
int dai_window_move(dai_window *, int, int) { return 0; }
int dai_window_position(dai_window *, int *x, int *y) {
    if (x) *x = 0;
    if (y) *y = 0;
    return 0;
}
void dai_window_resize(dai_window *, uint32_t, uint32_t) {}
void dai_window_tool_style(dai_window *, int) {}
void dai_window_cursor(dai_window *, int) {}
void dai_window_caption_color(dai_window *, uint32_t) {}
int dai_window_clipboard_set(dai_window *, const char *) { return 0; }
uint32_t dai_window_clipboard_get(dai_window *, char *out, uint32_t max) {
    if (out && max) out[0] = 0;
    return 0;
}
uint32_t dai_window_pick_file(dai_window *, const char *, const char *, char *out, uint32_t max) {
    if (out && max) out[0] = 0;
    return 0;
}
uint32_t dai_window_dropped_files(dai_window *, char *out, uint32_t max, int *, int *) {
    if (out && max) out[0] = 0;
    return 0;
}

} // extern "C"
