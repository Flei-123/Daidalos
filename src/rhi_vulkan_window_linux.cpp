// The window calls on Linux: opens the first window system that answers and
// forwards every later call to it. A backend is one entry in the list below.
#include "rhi_vulkan_window_backend.hpp"

#include <cstdio>
#include <string>

struct dai_window {
    const WindowBackend *backend;
    void *impl;
};

namespace {
// X11 comes first: a desktop with both reaches it through XWayland, and only
// that backend has mouse capture and cursor shapes. Wayland-only systems
// (OrientOS among them) fall through to the second entry.
const WindowBackend *const kBackends[] = {
#ifdef DAI_HAS_X11
    &kX11Window,
#endif
#ifdef DAI_HAS_WAYLAND
    &kWaylandWindow,
#endif
};
}

extern "C" {

dai_window *dai_window_open(dai_renderer *r, const char *title, uint32_t width, uint32_t height,
                            char *err, size_t err_len) {
    std::string failures;
    for (const WindowBackend *backend : kBackends) {
        char why[256] = "";
        if (void *impl = backend->open(r, title, width, height, why, sizeof(why)))
            return new dai_window{ backend, impl };
        if (!failures.empty()) failures += "; ";
        failures += std::string(backend->name) + ": " + why;
    }
    if (err && err_len) std::snprintf(err, err_len, "%s", failures.c_str());
    return nullptr;
}

void dai_window_close(dai_window *w) {
    if (!w) return;
    w->backend->close(w->impl);
    delete w;
}

void dai_window_keep_open(dai_window *w) {
    if (!w) return;
    w->backend->keep_open(w->impl);
}

int dai_window_poll(dai_window *w) {
    if (!w) return 0;
    return w->backend->poll(w->impl);
}

dai_result dai_window_present(dai_window *w) {
    if (!w) return DAI_ERR_STATE;
    return w->backend->present(w->impl);
}

int dai_window_key_down(dai_window *w, uint32_t key) {
    if (!w) return 0;
    return w->backend->key_down(w->impl, key);
}

uint32_t dai_window_text(dai_window *w, uint32_t *out, uint32_t max) {
    if (!w) return 0;
    return w->backend->text(w->impl, out, max);
}

int dai_window_clipboard_set(dai_window *w, const char *utf8) {
    if (!w) return 0;
    return w->backend->clipboard_set(w->impl, utf8);
}

uint32_t dai_window_clipboard_get(dai_window *w, char *out, uint32_t max) {
    if (!w) return 0;
    return w->backend->clipboard_get(w->impl, out, max);
}

uint32_t dai_window_pick_file(dai_window *w, const char *title, const char *filter, char *out, uint32_t max) {
    if (!w) return 0;
    return w->backend->pick_file(w->impl, title, filter, out, max);
}

float dai_window_wheel(dai_window *w) {
    if (!w) return 0;
    return w->backend->wheel(w->impl);
}

int dai_window_mouse(dai_window *w, int *x, int *y, uint32_t *buttons) {
    if (!w) return 0;
    return w->backend->mouse(w->impl, x, y, buttons);
}

int dai_window_mouse_capture(dai_window *w, int on) {
    if (!w) return 0;
    return w->backend->mouse_capture(w->impl, on);
}

int dai_window_mouse_captured(dai_window *w) {
    if (!w) return 0;
    return w->backend->mouse_captured(w->impl);
}

void dai_window_mouse_delta(dai_window *w, int *dx, int *dy) {
    if (!w) return;
    w->backend->mouse_delta(w->impl, dx, dy);
}

void dai_window_cursor(dai_window *w, int cursor) {
    if (!w) return;
    w->backend->cursor(w->impl, cursor);
}

float dai_window_dpi_scale(dai_window *w) {
    if (!w) return 1.0f;
    return w->backend->dpi_scale(w->impl);
}

void dai_window_caption_color(dai_window *w, uint32_t argb) {
    if (!w) return;
    w->backend->caption_color(w->impl, argb);
}

int dai_window_double_click(dai_window *w) {
    if (!w) return 0;
    return w->backend->double_click(w->impl);
}

uint32_t dai_window_dropped_files(dai_window *w, char *out, uint32_t max, int *x, int *y) {
    if (!w) return 0;
    return w->backend->dropped_files(w->impl, out, max, x, y);
}

void dai_window_source_rect(dai_window *w, int x, int y, int width, int height) {
    if (!w) return;
    w->backend->source_rect(w->impl, x, y, width, height);
}

int dai_window_move(dai_window *w, int x, int y) {
    if (!w) return 0;
    return w->backend->move(w->impl, x, y);
}

int dai_window_position(dai_window *w, int *x, int *y) {
    if (!w) return 0;
    return w->backend->position(w->impl, x, y);
}

void dai_window_resize(dai_window *w, uint32_t width, uint32_t height) {
    if (!w) return;
    w->backend->resize(w->impl, width, height);
}

void dai_window_fullscreen(dai_window *w, int on) {
    if (!w) return;
    w->backend->fullscreen(w->impl, on);
}

void dai_window_tool_style(dai_window *w, int on) {
    if (!w) return;
    w->backend->tool_style(w->impl, on);
}

void dai_window_size(dai_window *w, uint32_t *width, uint32_t *height) {
    if (!w) return;
    w->backend->size(w->impl, width, height);
}

} // extern "C"
