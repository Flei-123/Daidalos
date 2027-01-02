// Daidalos - window backend #2: Wayland.
//
// Same calls as the X11 backend, same contract: present is a BLIT of the
// finished offscreen frame, never a second render path. Both are linked in and
// rhi_vulkan_window_linux.cpp picks one when the window opens.
//
// Wayland differs from X11 in ways that matter here:
//   * there is no "window position" and no server side decoration to rely on
//   * the compositor drives the lifecycle: you must ack every configure
//   * a surface has no size until the compositor says so, so the swapchain is
//     created after the first configure round trip, not before
//   * input arrives through wl_seat capabilities, which can appear late
//
// Tested headless against weston --backend=headless: no display hardware
// required, which is the same trick the X11 backend uses with Xvfb.

#include "rhi_vulkan_present.hpp"
#include "rhi_vulkan_window_backend.hpp"
#include "wayland_keyboard.hpp"
#include "window_key_table.hpp"

#include <wayland-client.h>
#include "generated/xdg-shell-client-protocol.h"
#include <vulkan/vulkan_wayland.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace dai_wayland {

struct dai_window;
void dai_window_close(dai_window *w);

struct dai_window : Presenter {
    float wheel = 0.0f;

    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    wl_compositor *compositor = nullptr;
    xdg_wm_base *wm_base = nullptr;
    wl_seat *seat = nullptr;
    wl_keyboard *keyboard = nullptr;
    wl_pointer *pointer = nullptr;

    wl_surface *surface = nullptr;
    xdg_surface *xsurface = nullptr;
    xdg_toplevel *toplevel = nullptr;

    bool configured = false;
    bool open = true;
    uint32_t pending_w = 0, pending_h = 0;

    KeyTable keys;
    WaylandKeyboard layout;
    uint32_t text[64] = {};
    uint32_t text_head = 0, text_tail = 0;
    int mouse_x = 0, mouse_y = 0;
    uint32_t buttons = 0;
};

namespace {

// ---- listeners

void wm_ping(void *, xdg_wm_base *base, uint32_t serial) { xdg_wm_base_pong(base, serial); }
const xdg_wm_base_listener kWmListener = { wm_ping };

void xsurf_configure(void *data, xdg_surface *xs, uint32_t serial) {
    dai_window *w = (dai_window *)data;
    xdg_surface_ack_configure(xs, serial);
    w->configured = true;
}
const xdg_surface_listener kXSurfListener = { xsurf_configure };

void top_configure(void *data, xdg_toplevel *, int32_t width, int32_t height, wl_array *) {
    dai_window *w = (dai_window *)data;
    if (width > 0 && height > 0) { w->pending_w = (uint32_t)width; w->pending_h = (uint32_t)height; }
}
void top_close(void *data, xdg_toplevel *) { ((dai_window *)data)->open = false; }
const xdg_toplevel_listener kTopListener = { .configure = top_configure, .close = top_close };

void kb_keymap(void *data, wl_keyboard *, uint32_t format, int fd, uint32_t size) {
    dai_window *w = (dai_window *)data;
    void *text = format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1
                     ? mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
    if (text == MAP_FAILED || !w->layout.load((const char *)text, size))
        std::fprintf(stderr, "wayland: no usable keymap (format %u), the keyboard stays silent\n", format);
    if (text != MAP_FAILED) munmap(text, size);
    close(fd);
}
void kb_enter(void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {}
// The releases of keys held across a focus change go to another window.
void kb_leave(void *data, wl_keyboard *, uint32_t, wl_surface *) { ((dai_window *)data)->keys.clear(); }
void push_text(dai_window *w, uint32_t character) {
    const uint32_t next = (w->text_head + 1) % 64;
    if (character < 32 || character == 127 || next == w->text_tail) return;
    w->text[w->text_head] = character;
    w->text_head = next;
}
void kb_key(void *data, wl_keyboard *, uint32_t, uint32_t, uint32_t key, uint32_t state) {
    dai_window *w = (dai_window *)data;
    const bool down = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    const uint32_t keysym = w->layout.keysym(key);
    w->keys.set(keysym, down);
    if (down) push_text(w, w->layout.character(key));
    if (down && keysym == DAI_KEY_ESCAPE) w->open = false;
}
void kb_modifiers(void *data, wl_keyboard *, uint32_t, uint32_t depressed, uint32_t latched,
                  uint32_t locked, uint32_t group) {
    ((dai_window *)data)->layout.modifiers(depressed, latched, locked, group);
}
void kb_repeat(void *, wl_keyboard *, int32_t, int32_t) {}
const wl_keyboard_listener kKbListener = { .keymap = kb_keymap, .enter = kb_enter, .leave = kb_leave,
                                           .key = kb_key, .modifiers = kb_modifiers, .repeat_info = kb_repeat };

void pt_enter(void *, wl_pointer *, uint32_t, wl_surface *, wl_fixed_t, wl_fixed_t) {}
void pt_leave(void *, wl_pointer *, uint32_t, wl_surface *) {}
void pt_motion(void *data, wl_pointer *, uint32_t, wl_fixed_t x, wl_fixed_t y) {
    dai_window *w = (dai_window *)data;
    w->mouse_x = wl_fixed_to_int(x);
    w->mouse_y = wl_fixed_to_int(y);
}
void pt_button(void *data, wl_pointer *, uint32_t, uint32_t, uint32_t button, uint32_t state) {
    dai_window *w = (dai_window *)data;
    uint32_t bit = 1u << (button == BTN_LEFT ? 1 : button == BTN_MIDDLE ? 2 : 3);
    if (state) w->buttons |= bit; else w->buttons &= ~bit;
}
void pt_axis(void *data, wl_pointer *, uint32_t, uint32_t axis, wl_fixed_t value) {
    // Vertical axis only; wl_fixed is 1/256th and a notch is ~10 units.
    if (axis != 0) return;
    dai_window *w = (dai_window *)data;
    if (w) w->wheel -= (float)wl_fixed_to_double(value) / 10.0f;
}
void pt_frame(void *, wl_pointer *) {}
void pt_axis_source(void *, wl_pointer *, uint32_t) {}
void pt_axis_stop(void *, wl_pointer *, uint32_t, uint32_t) {}
void pt_axis_discrete(void *, wl_pointer *, uint32_t, int32_t) {}
// wl_pointer gained members over time; designated initialisers keep this
// compiling against whichever libwayland version the distribution ships
const wl_pointer_listener kPtListener = {
    .enter = pt_enter, .leave = pt_leave, .motion = pt_motion, .button = pt_button,
    .axis = pt_axis, .frame = pt_frame, .axis_source = pt_axis_source,
    .axis_stop = pt_axis_stop, .axis_discrete = pt_axis_discrete,
};

void seat_caps(void *data, wl_seat *seat, uint32_t caps) {
    dai_window *w = (dai_window *)data;
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !w->keyboard) {
        w->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(w->keyboard, &kKbListener, w);
    }
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !w->pointer) {
        w->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(w->pointer, &kPtListener, w);
    }
}
void seat_name(void *, wl_seat *, const char *) {}
const wl_seat_listener kSeatListener = { seat_caps, seat_name };

void reg_global(void *data, wl_registry *reg, uint32_t id, const char *iface, uint32_t version) {
    dai_window *w = (dai_window *)data;
    if (!std::strcmp(iface, wl_compositor_interface.name))
        w->compositor = (wl_compositor *)wl_registry_bind(reg, id, &wl_compositor_interface, version < 4 ? version : 4);
    else if (!std::strcmp(iface, xdg_wm_base_interface.name)) {
        w->wm_base = (xdg_wm_base *)wl_registry_bind(reg, id, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(w->wm_base, &kWmListener, w);
    } else if (!std::strcmp(iface, wl_seat_interface.name)) {
        w->seat = (wl_seat *)wl_registry_bind(reg, id, &wl_seat_interface, version < 5 ? version : 5);
        wl_seat_add_listener(w->seat, &kSeatListener, w);
    }
}
void reg_remove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener kRegListener = { reg_global, reg_remove };

// Never waits. wl_display_dispatch_pending alone does not read the socket, so
// input would only arrive when presenting happens to read it.
bool read_events(wl_display *display) {
    while (wl_display_prepare_read(display) != 0)
        if (wl_display_dispatch_pending(display) < 0) return false;
    wl_display_flush(display);
    pollfd socket = { wl_display_get_fd(display), POLLIN, 0 };
    if (::poll(&socket, 1, 0) > 0) {
        if (wl_display_read_events(display) < 0 && errno != EAGAIN) return false;
    } else {
        wl_display_cancel_read(display);
    }
    return wl_display_dispatch_pending(display) >= 0;
}

} // namespace

dai_window *dai_window_open(dai_renderer *r, const char *title, uint32_t width, uint32_t height,
                            char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_window * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    if (!r) return bail("no renderer");
    if (!r->has_surface_ext) return bail("instance was created without VK_KHR_wayland_surface");
    if (!r->has_swapchain_ext) return bail("device does not support VK_KHR_swapchain");

    dai_window *w = new dai_window();
    w->r = r;
    w->width = width ? width : r->shown.width;
    w->height = height ? height : r->shown.height;

    w->display = wl_display_connect(nullptr);
    if (!w->display) { delete w; return bail("cannot connect to a Wayland display (WAYLAND_DISPLAY set?)"); }

    w->registry = wl_display_get_registry(w->display);
    wl_registry_add_listener(w->registry, &kRegListener, w);
    wl_display_roundtrip(w->display);        // globals
    wl_display_roundtrip(w->display);        // seat capabilities

    if (!w->compositor || !w->wm_base) { dai_window_close(w); return bail("compositor lacks wl_compositor or xdg_wm_base"); }

    w->surface = wl_compositor_create_surface(w->compositor);
    w->xsurface = xdg_wm_base_get_xdg_surface(w->wm_base, w->surface);
    xdg_surface_add_listener(w->xsurface, &kXSurfListener, w);
    w->toplevel = xdg_surface_get_toplevel(w->xsurface);
    xdg_toplevel_add_listener(w->toplevel, &kTopListener, w);
    xdg_toplevel_set_title(w->toplevel, title ? title : "Daidalos");
    xdg_toplevel_set_app_id(w->toplevel, "daidalos");
    wl_surface_commit(w->surface);

    // the surface has no size until the compositor has configured it
    while (!w->configured && wl_display_dispatch(w->display) != -1) {}
    if (w->pending_w && w->pending_h) { w->width = w->pending_w; w->height = w->pending_h; }
    wl_surface_commit(w->surface);

    VkWaylandSurfaceCreateInfoKHR sci{ VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR };
    sci.display = w->display;
    sci.surface = w->surface;
    if (vkCreateWaylandSurfaceKHR(r->instance, &sci, nullptr, &w->vk_surface) != VK_SUCCESS)
        { dai_window_close(w); return bail("vkCreateWaylandSurfaceKHR failed"); }

    if (const char *failed = vk_presenter_open(w)) { dai_window_close(w); return bail(failed); }
    return w;
}

void dai_window_close(dai_window *w) {
    if (!w) return;
    vk_presenter_close(w);
    if (w->toplevel) xdg_toplevel_destroy(w->toplevel);
    if (w->xsurface) xdg_surface_destroy(w->xsurface);
    if (w->surface) wl_surface_destroy(w->surface);
    if (w->keyboard) wl_keyboard_destroy(w->keyboard);
    if (w->pointer) wl_pointer_destroy(w->pointer);
    if (w->seat) wl_seat_destroy(w->seat);
    if (w->wm_base) xdg_wm_base_destroy(w->wm_base);
    if (w->compositor) wl_compositor_destroy(w->compositor);
    if (w->registry) wl_registry_destroy(w->registry);
    w->layout.release();
    if (w->display) wl_display_disconnect(w->display);
    delete w;
}

void dai_window_keep_open(dai_window *w) { if (w) w->open = true; }

int dai_window_poll(dai_window *w) {
    if (!w || !w->open) return 0;
    if (!read_events(w->display)) w->open = false;
    if (w->pending_w && (w->pending_w != w->width || w->pending_h != w->height)) {
        w->width = w->pending_w; w->height = w->pending_h;
        vk_presenter_rebuild(w);
    }
    return w->open ? 1 : 0;
}

dai_result dai_window_present(dai_window *w) {
    if (!w || !w->open) return DAI_ERR_STATE;
    const dai_result shown = vk_present(w);
    wl_display_flush(w->display);
    return shown;
}

int dai_window_key_down(dai_window *w, uint32_t keysym) { return (w && w->keys.down(keysym)) ? 1 : 0; }

uint32_t dai_window_text(dai_window *w, uint32_t *out, uint32_t max) {
    if (!w || !out || !max) return 0;
    uint32_t n = 0;
    while (w->text_tail != w->text_head && n + 1 < max) {
        out[n++] = w->text[w->text_tail];
        w->text_tail = (w->text_tail + 1) % 64;
    }
    out[n] = 0;
    return n;
}

// The clipboard needs wl_data_device, which is not bound: the host keeps its own.
int dai_window_clipboard_set(dai_window *, const char *) { return 0; }
uint32_t dai_window_clipboard_get(dai_window *, char *out, uint32_t max) {
    if (out && max) out[0] = 0;
    return 0;
}

// No portable file dialog on Linux, so the desktop's own is asked for by
// name: zenity on GNOME, kdialog on KDE. Neither present means 0, and the
// caller keeps its plain path field - which is the same contract the
// clipboard bridge above has.
uint32_t dai_window_pick_file(dai_window *w, const char *title,
                              const char *filter, char *out, uint32_t max) {
    (void)w;
    if (!out || !max) return 0;
    out[0] = 0;
    const char *t = (title && title[0]) ? title : "Open";
    char cmd[1024];
    std::snprintf(cmd, sizeof(cmd),
                  "command -v zenity >/dev/null 2>&1 && "
                  "zenity --file-selection --title='%s' 2>/dev/null || "
                  "(command -v kdialog >/dev/null 2>&1 && kdialog --getopenfilename 2>/dev/null)",
                  t);
    (void)filter;
    FILE *f = popen(cmd, "r");
    if (!f) return 0;
    size_t n = fread(out, 1, max - 1, f);
    pclose(f);
    out[n] = 0;
    while (n && (out[n - 1] == '\n' || out[n - 1] == '\r')) out[--n] = 0;
    return (uint32_t)n;
}

float dai_window_wheel(dai_window *w) {
    if (!w) return 0.0f;
    float v = w->wheel;
    w->wheel = 0.0f;
    return v;
}

int dai_window_mouse(dai_window *w, int *x, int *y, uint32_t *buttons) {
    if (!w) return 0;
    // The finished frame is BLITTED onto the window, stretched from the
    // renderer's resolution to whatever size the window happens to be. So a
    // pointer position in window pixels does not address the picture the host
    // drew - and a host that hit tests a gizmo against it misses by exactly the
    // stretch factor. Resize the window and the miss grows.
    //
    // Handing back window pixels and expecting every caller to divide is how
    // that bug gets written once per program. The mouse is reported in the
    // same space as the frame.
    const dai_renderer *r = w->r;
    const double sx = (w->width  && r->shown.width)  ? (double)r->shown.width  / (double)w->width  : 1.0;
    const double sy = (w->height && r->shown.height) ? (double)r->shown.height / (double)w->height : 1.0;
    if (x) *x = (int)((double)w->mouse_x * sx);
    if (y) *y = (int)((double)w->mouse_y * sy);
    if (buttons) *buttons = w->buttons;
    return 1;
}

int dai_window_mouse_capture(dai_window *w, int on) {
    /* Wayland has pointer-constraints + relative-pointer for exactly this, but
     * this backend does not bind those protocols yet. Saying so beats
     * pretending: the host then knows the pointer is still free. */
    (void)w; (void)on; return 0;
}
int dai_window_mouse_captured(dai_window *w) { (void)w; return 0; }
void dai_window_mouse_delta(dai_window *w, int *dx, int *dy) {
    (void)w; if (dx) *dx = 0; if (dy) *dy = 0;
}

void dai_window_cursor(dai_window *w, int cursor) {
    // Wayland has no "set the cursor" call: a client owns the pointer surface
    // and has to load a cursor theme, make a surface and attach the right
    // frame to it. That is a feature of its own, not three lines here, and the
    // editor runs on X11 and Win32 - so this is a documented no-op rather than
    // a stub that pretends.
    (void)w; (void)cursor;
}

float dai_window_dpi_scale(dai_window *w) {
    (void)w;
    return 1.0f;   /* X11/Wayland report scale through other channels */
}

void dai_window_caption_color(dai_window *w, uint32_t argb) {
    // X11/Wayland paint their own server-side decorations; there is nothing
    // here to recolour. The call exists so hosts compile unchanged.
    (void)w; (void)argb;
}

int dai_window_double_click(dai_window *w) { (void)w; return 0; }

// Wayland's drag and drop rides on wl_data_device, which needs a data device
// manager, an offer listener and a pipe read per drop. Not wired yet; saying
// so with a 0 is the same contract the clipboard bridge has here, and a host
// that gets 0 simply never sees a drop.
uint32_t dai_window_dropped_files(dai_window *w, char *out, uint32_t max, int *x, int *y) {
    (void)w; (void)max; (void)x; (void)y;
    if (out && max) out[0] = 0;
    return 0;
}

void dai_window_source_rect(dai_window *w, int x, int y, int width, int height) {
    if (!w) return;
    w->src_x = x; w->src_y = y; w->src_w = width; w->src_h = height;
}

// Wayland does not let a client place itself. That is not an oversight in this
// file, it is the protocol: the compositor owns window positions so a program
// cannot cover another one's dialog or park itself off screen. Saying so with
// a 0 is honest; pretending to move and doing nothing is not.
int dai_window_move(dai_window *w, int x, int y) { (void)w; (void)x; (void)y; return 0; }
int dai_window_position(dai_window *w, int *x, int *y) {
    (void)w;
    if (x) *x = 0;
    if (y) *y = 0;
    return 0;
}

void dai_window_resize(dai_window *w, uint32_t width, uint32_t height) {
    if (!w || !width || !height) return;
    w->pending_w = width; w->pending_h = height;
}

void dai_window_fullscreen(dai_window *w, int on) {
    if (!w || !w->toplevel) return;
    if (on) xdg_toplevel_set_fullscreen(w->toplevel, nullptr);
    else xdg_toplevel_unset_fullscreen(w->toplevel);
}

void dai_window_tool_style(dai_window *w, int on) { (void)w; (void)on; }

void dai_window_size(dai_window *w, uint32_t *width, uint32_t *height) {
    if (!w) return;
    if (width) *width = w->width;
    if (height) *height = w->height;
}

} // namespace dai_wayland

const WindowBackend kWaylandWindow = DAI_WINDOW_BACKEND(dai_wayland, "Wayland");
