// Daidalos - window and presentation (X11 + VK_KHR_swapchain).
//
// Deliberately a CONSUMER of the finished frame, not a second rendering path:
// dai_render_frame always draws into the offscreen target, and presenting is a
// blit from that target onto a swapchain image. Consequences worth having:
//
//   * the headless tests and the on screen build run the identical code
//   * resizing never invalidates the renderer, only the swapchain
//   * a Win32, Wayland or Metal window is this file again, ~300 lines, and
//     nothing else in the engine changes
//
// The cost is one full screen blit per frame. At 1080p that is well under a
// millisecond and buys the entire property above.

#include "rhi_vulkan_present.hpp"
#include "rhi_vulkan_window_backend.hpp"
#include "window_key_table.hpp"
#include "dai_ui.h"            // DAI_CURSOR_NONE
#include "dai_font.h"

#include <X11/Xlib.h>
#include <X11/Xatom.h>       /* XA_ATOM: the XdndAware property is a list of them */
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <vulkan/vulkan_xlib.h>

#include <cstdio>
#include <cstring>

namespace dai_x11 {

struct dai_window;
void dai_window_close(dai_window *w);

struct dai_window : Presenter {
    Display *dpy = nullptr;
    Window win = 0;
    Atom wm_delete = 0;
    bool open = true;

    // input state, filled by dai_window_poll
    KeyTable keys;
    int mouse_x = 0, mouse_y = 0;
    // Mouse look. While captured the pointer is invisible and warped back to
    // the middle after every move, so it can never reach an edge; what the
    // host reads is the distance it travelled, not where it ended up.
    bool captured = false;
    int  cap_dx = 0, cap_dy = 0;
    Cursor blank_cursor = 0;
    bool ignore_next_motion = false;
    uint32_t buttons = 0;

    // Text events from XLookupString: one code point per press, shift and
    // compose already applied - what a text field wants, unlike "held".
    uint32_t text[64] = { 0 };
    uint32_t text_head = 0, text_tail = 0;
    float    wheel = 0.0f;

    // Pointer shapes, created on first use. X11 has them built in (the "cursor
    // font"), so this costs nothing until something asks for one.
    Cursor cursors[7] = { 0, 0, 0, 0, 0, 0, 0 };
    int    cursor_now = -1;

    // XDND, receiver side. X11 has no "drop" event: a drop is a conversation
    // of ClientMessages with the dragging program, ending in a selection
    // transfer - which is why this is six atoms and a state machine instead
    // of one case label.
    Atom xdnd_aware = 0, xdnd_enter = 0, xdnd_position = 0, xdnd_status = 0;
    Atom xdnd_drop = 0, xdnd_finished = 0, xdnd_selection = 0, xdnd_action_copy = 0;
    Atom xdnd_type_list = 0, xdnd_uri_list = 0;
    Window xdnd_source = 0;
    Atom   xdnd_type = 0;        // what the source offers that we can read
    int    xdnd_version = 0;
    char     dropped[4096] = { 0 };
    uint32_t dropped_len = 0;
    uint32_t dropped_count = 0;
    int      drop_x = 0, drop_y = 0;

    // Double click: X11 does not have one. It hands out presses with a
    // millisecond timestamp and leaves the policy to the toolkit - 400 ms and
    // 4 px is what every toolkit picks.
    unsigned long last_press_time = 0;
    int  last_press_x = -999, last_press_y = -999;
    int  dbl_click = 0;
};

namespace {


int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// "file:///home/me/a%20file.png\r\n..." -> one absolute path per line. Only
// file:// URIs: a drag from a browser hands over an http one, and downloading
// it is not something a window backend should decide to do.
void xdnd_take_uri_list(dai_window *w, const char *text, size_t n) {
    size_t i = 0;
    while (i < n) {
        size_t e = i;
        while (e < n && text[e] != '\n' && text[e] != '\r') ++e;
        const char *line = text + i;
        size_t len = e - i;
        i = e;
        while (i < n && (text[i] == '\n' || text[i] == '\r')) ++i;
        if (!len || line[0] == '#') continue;
        const char *pfx = "file://";
        size_t pl = 7;
        if (len <= pl || std::strncmp(line, pfx, pl) != 0) continue;
        const char *p = line + pl;
        size_t rem = len - pl;
        // file://host/path is legal; we only ever see an empty host in
        // practice, and a remote one is not a path we could open anyway.
        while (rem && *p != '/') { ++p; --rem; }
        char out[1024];
        size_t o = 0;
        for (size_t k = 0; k < rem && o + 1 < sizeof(out); ++k) {
            if (p[k] == '%' && k + 2 < rem) {
                int hi = hexv(p[k + 1]), lo = hexv(p[k + 2]);
                if (hi >= 0 && lo >= 0) { out[o++] = (char)(hi * 16 + lo); k += 2; continue; }
            }
            out[o++] = p[k];
        }
        out[o] = 0;
        if (!o) continue;
        if (w->dropped_len + o + 2 >= sizeof(w->dropped)) break;
        std::memcpy(w->dropped + w->dropped_len, out, o);
        w->dropped_len += (uint32_t)o;
        w->dropped[w->dropped_len++] = '\n';
        w->dropped[w->dropped_len] = 0;
        ++w->dropped_count;
    }
}

// A cursor made of one transparent pixel: X11 has no "hide the pointer", only "use this shape".
Cursor blank_cursor_of(dai_window *w) {
    if (!w->blank_cursor) {
        char none[8] = { 0 };
        Pixmap pm = XCreateBitmapFromData(w->dpy, w->win, none, 8, 8);
        XColor black{};
        w->blank_cursor = XCreatePixmapCursor(w->dpy, pm, pm, &black, &black, 0, 0);
        XFreePixmap(w->dpy, pm);
    }
    return w->blank_cursor;
}

} // namespace

dai_window *dai_window_open(dai_renderer *r, const char *title, uint32_t width, uint32_t height,
                            char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_window * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    if (!r) return bail("no renderer");
    if (!r->has_surface_ext) return bail("instance was created without VK_KHR_xlib_surface");
    if (!r->has_swapchain_ext) return bail("device does not support VK_KHR_swapchain");

    dai_window *w = new dai_window();
    w->r = r;
    w->width = width ? width : r->shown.width;
    w->height = height ? height : r->shown.height;

    w->dpy = XOpenDisplay(nullptr);
    if (!w->dpy) { delete w; return bail("cannot open X display (is DISPLAY set?)"); }

    int screen = DefaultScreen(w->dpy);
    w->win = XCreateSimpleWindow(w->dpy, RootWindow(w->dpy, screen), 0, 0, w->width, w->height, 0,
                                 BlackPixel(w->dpy, screen), BlackPixel(w->dpy, screen));
    XStoreName(w->dpy, w->win, title ? title : "Daidalos");
    XSelectInput(w->dpy, w->win, ExposureMask | KeyPressMask | KeyReleaseMask |
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    w->wm_delete = XInternAtom(w->dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(w->dpy, w->win, &w->wm_delete, 1);
    // XDND: announcing version 5 on the window is the whole of "this window
    // accepts drops". Everything else happens in the message pump.
    w->xdnd_aware       = XInternAtom(w->dpy, "XdndAware", False);
    w->xdnd_enter       = XInternAtom(w->dpy, "XdndEnter", False);
    w->xdnd_position    = XInternAtom(w->dpy, "XdndPosition", False);
    w->xdnd_status      = XInternAtom(w->dpy, "XdndStatus", False);
    w->xdnd_drop        = XInternAtom(w->dpy, "XdndDrop", False);
    w->xdnd_finished    = XInternAtom(w->dpy, "XdndFinished", False);
    w->xdnd_selection   = XInternAtom(w->dpy, "XdndSelection", False);
    w->xdnd_action_copy = XInternAtom(w->dpy, "XdndActionCopy", False);
    w->xdnd_type_list   = XInternAtom(w->dpy, "XdndTypeList", False);
    w->xdnd_uri_list    = XInternAtom(w->dpy, "text/uri-list", False);
    {
        long version = 5;
        XChangeProperty(w->dpy, w->win, w->xdnd_aware, XA_ATOM, 32,
                        PropModeReplace, (unsigned char *)&version, 1);
    }
    XMapWindow(w->dpy, w->win);
    XFlush(w->dpy);

    VkXlibSurfaceCreateInfoKHR sci{ VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR };
    sci.dpy = w->dpy; sci.window = w->win;
    if (vkCreateXlibSurfaceKHR(r->instance, &sci, nullptr, &w->vk_surface) != VK_SUCCESS)
        { dai_window_close(w); return bail("vkCreateXlibSurfaceKHR failed"); }

    if (const char *failed = vk_presenter_open(w)) { dai_window_close(w); return bail(failed); }
    return w;
}

void dai_window_close(dai_window *w) {
    if (!w) return;
    vk_presenter_close(w);
    if (w->dpy) {
        if (w->win) XDestroyWindow(w->dpy, w->win);
        XCloseDisplay(w->dpy);
    }
    delete w;
}

void dai_window_keep_open(dai_window *w) { if (w) w->open = true; }

int dai_window_poll(dai_window *w) {
    if (!w || !w->open) return 0;
    while (XPending(w->dpy)) {
        XEvent e;
        XNextEvent(w->dpy, &e);
        switch (e.type) {
        case SelectionNotify:
            // The answer to the XConvertSelection sent from XdndDrop: a
            // text/uri-list, which is "file:///path" lines with the awkward
            // characters percent encoded.
            if (e.xselection.property == None) break;
            if (e.xselection.selection != w->xdnd_selection) break;
            {
                Atom type = 0; int fmt = 0;
                unsigned long items = 0, after = 0;
                unsigned char *data = nullptr;
                if (XGetWindowProperty(w->dpy, w->win, w->xdnd_selection, 0, 65536, True,
                                       AnyPropertyType, &type, &fmt, &items, &after,
                                       &data) == Success && data) {
                    xdnd_take_uri_list(w, (const char *)data, (size_t)items);
                    XFree(data);
                }
                if (w->xdnd_source) {
                    XEvent r{};
                    r.xclient.type = ClientMessage;
                    r.xclient.display = w->dpy;
                    r.xclient.window = w->xdnd_source;
                    r.xclient.message_type = w->xdnd_finished;
                    r.xclient.format = 32;
                    r.xclient.data.l[0] = (long)w->win;
                    r.xclient.data.l[1] = 1;
                    r.xclient.data.l[2] = (long)w->xdnd_action_copy;
                    XSendEvent(w->dpy, w->xdnd_source, False, NoEventMask, &r);
                    XFlush(w->dpy);
                }
                w->xdnd_source = 0;
            }
            break;
        case ClientMessage:
            if ((Atom)e.xclient.data.l[0] == w->wm_delete) { w->open = false; break; }
            if (e.xclient.message_type == w->xdnd_enter) {
                w->xdnd_source = (Window)e.xclient.data.l[0];
                w->xdnd_version = (int)(((unsigned long)e.xclient.data.l[1]) >> 24);
                w->xdnd_type = 0;
                if (e.xclient.data.l[1] & 1) {
                    // More than three types: they are in a property instead.
                    Atom type = 0; int fmt = 0;
                    unsigned long items = 0, after = 0;
                    unsigned char *data = nullptr;
                    if (XGetWindowProperty(w->dpy, w->xdnd_source, w->xdnd_type_list, 0, 64,
                                           False, XA_ATOM, &type, &fmt, &items, &after,
                                           &data) == Success && data) {
                        Atom *ats = (Atom *)data;
                        for (unsigned long i = 0; i < items; ++i)
                            if (ats[i] == w->xdnd_uri_list) { w->xdnd_type = ats[i]; break; }
                        XFree(data);
                    }
                } else {
                    for (int i = 2; i <= 4; ++i)
                        if ((Atom)e.xclient.data.l[i] == w->xdnd_uri_list)
                            { w->xdnd_type = w->xdnd_uri_list; break; }
                }
                break;
            }
            if (e.xclient.message_type == w->xdnd_position) {
                // Root coordinates on the wire; the editor thinks in client
                // ones, so translate before storing.
                int rx = (int)(e.xclient.data.l[2] >> 16);
                int ry = (int)(e.xclient.data.l[2] & 0xFFFF);
                int cx = 0, cy = 0; Window child = 0;
                XTranslateCoordinates(w->dpy, DefaultRootWindow(w->dpy), w->win,
                                      rx, ry, &cx, &cy, &child);
                w->drop_x = cx; w->drop_y = cy;
                XEvent r{};
                r.xclient.type = ClientMessage;
                r.xclient.display = w->dpy;
                r.xclient.window = (Window)e.xclient.data.l[0];
                r.xclient.message_type = w->xdnd_status;
                r.xclient.format = 32;
                r.xclient.data.l[0] = (long)w->win;
                r.xclient.data.l[1] = w->xdnd_type ? 1 : 0;   // bit 0: we accept
                r.xclient.data.l[2] = 0;                      // no "silent" rect
                r.xclient.data.l[3] = 0;
                r.xclient.data.l[4] = (long)w->xdnd_action_copy;
                XSendEvent(w->dpy, (Window)e.xclient.data.l[0], False, NoEventMask, &r);
                XFlush(w->dpy);
                break;
            }
            if (e.xclient.message_type == w->xdnd_drop) {
                w->xdnd_source = (Window)e.xclient.data.l[0];
                if (!w->xdnd_type) {
                    XEvent r{};
                    r.xclient.type = ClientMessage;
                    r.xclient.display = w->dpy;
                    r.xclient.window = w->xdnd_source;
                    r.xclient.message_type = w->xdnd_finished;
                    r.xclient.format = 32;
                    r.xclient.data.l[0] = (long)w->win;
                    XSendEvent(w->dpy, w->xdnd_source, False, NoEventMask, &r);
                    w->xdnd_source = 0;
                } else {
                    Time t = (Time)e.xclient.data.l[2];
                    XConvertSelection(w->dpy, w->xdnd_selection, w->xdnd_type,
                                      w->xdnd_selection, w->win, t);
                }
                break;
            }
            break;
        case KeyPress: case KeyRelease: {
            KeySym ks = XLookupKeysym(&e.xkey, 0);
            w->keys.set((uint32_t)ks, e.type == KeyPress);
            if (e.type == KeyPress) {
                // The text half of the same press. Control keys (backspace,
                // tab, enter) stay out of the stream - the fields read those
                // as keys.
                char buf[16];
                KeySym sym = 0;
                int n = XLookupString(&e.xkey, buf, (int)sizeof(buf) - 1, &sym, nullptr);
                if (n > 0) {
                    // XLookupString answers in the locale's encoding - on a
                    // UTF-8 locale that is UTF-8, and the decoder the font
                    // loader already has eats it directly.
                    uint32_t off = 0;
                    while (off < (uint32_t)n) {
                        uint32_t cp = dai_utf8_next(buf, &off);
                        if (!cp) break;
                        if (cp >= 0x20 && cp != 0x7F) {
                            uint32_t next = (w->text_head + 1) % 64;
                            if (next != w->text_tail) {
                                w->text[w->text_head] = cp;
                                w->text_head = next;
                            }
                        }
                    }
                }
            }
            break;
        }
        case ButtonPress:
            // X11 reports the wheel as buttons 4 and 5. They must not land in
            // the button mask, or "middle drag" would trigger on every scroll.
            if (e.xbutton.button == 4) w->wheel += 1.0f;
            else if (e.xbutton.button == 5) w->wheel -= 1.0f;
            else {
                w->buttons |= (1u << e.xbutton.button);
                if (e.xbutton.button == 1) {
                    long dt = (long)(e.xbutton.time - w->last_press_time);
                    int dx = e.xbutton.x - w->last_press_x, dy = e.xbutton.y - w->last_press_y;
                    if (dt > 0 && dt < 400 && dx * dx + dy * dy <= 16) w->dbl_click = 1;
                    w->last_press_time = e.xbutton.time;
                    w->last_press_x = e.xbutton.x;
                    w->last_press_y = e.xbutton.y;
                }
            }
            break;
        case ButtonRelease:
            if (e.xbutton.button != 4 && e.xbutton.button != 5)
                w->buttons &= ~(1u << e.xbutton.button);
            break;
        case MotionNotify:
            if (w->captured) {
                int cx = (int)w->width / 2, cy = (int)w->height / 2;
                if (w->ignore_next_motion && e.xmotion.x == cx && e.xmotion.y == cy) {
                    // our own XWarpPointer coming back as an event; not movement
                    w->ignore_next_motion = false;
                    break;
                }
                w->cap_dx += e.xmotion.x - cx;
                w->cap_dy += e.xmotion.y - cy;
                w->mouse_x = cx; w->mouse_y = cy;
                if (e.xmotion.x != cx || e.xmotion.y != cy) {
                    w->ignore_next_motion = true;
                    XWarpPointer(w->dpy, None, w->win, 0, 0, 0, 0, cx, cy);
                }
                break;
            }
            w->mouse_x = e.xmotion.x; w->mouse_y = e.xmotion.y; break;
        case ConfigureNotify:
            if ((uint32_t)e.xconfigure.width != w->width || (uint32_t)e.xconfigure.height != w->height) {
                w->width = (uint32_t)e.xconfigure.width;
                w->height = (uint32_t)e.xconfigure.height;
                vk_presenter_rebuild(w);
            }
            break;
        default: break;
        }
    }
    return w->open ? 1 : 0;
}

dai_result dai_window_present(dai_window *w) {
    if (!w || !w->open) return DAI_ERR_STATE;
    return vk_present(w);
}

void dai_window_source_rect(dai_window *w, int x, int y, int width, int height) {
    if (!w) return;
    w->src_x = x; w->src_y = y; w->src_w = width; w->src_h = height;
}

int dai_window_move(dai_window *w, int x, int y) {
    if (!w || !w->dpy || !w->win) return 0;
    XMoveWindow(w->dpy, w->win, x, y);
    XFlush(w->dpy);
    return 1;
}

int dai_window_position(dai_window *w, int *x, int *y) {
    if (!w || !w->dpy || !w->win) return 0;
    // XGetGeometry answers in the PARENT's coordinates, and a window managed
    // by a window manager has been reparented into a frame - so it answers
    // the offset inside the title bar decoration, not the desktop. Translating
    // to the root window is the question that was actually asked.
    Window child = 0;
    int rx = 0, ry = 0;
    if (!XTranslateCoordinates(w->dpy, w->win, DefaultRootWindow(w->dpy), 0, 0, &rx, &ry, &child))
        return 0;
    if (x) *x = rx;
    if (y) *y = ry;
    return 1;
}

void dai_window_resize(dai_window *w, uint32_t width, uint32_t height) {
    if (!w || !w->dpy || !w->win || !width || !height) return;
    XResizeWindow(w->dpy, w->win, width, height);
    XFlush(w->dpy);
}

void dai_window_fullscreen(dai_window *w, int on) {
    if (!w || !w->dpy || !w->win) return;
    // Asked of the window manager, which knows the screens and puts the window back afterwards.
    XEvent e{};
    e.xclient.type = ClientMessage;
    e.xclient.window = w->win;
    e.xclient.message_type = XInternAtom(w->dpy, "_NET_WM_STATE", False);
    e.xclient.format = 32;
    e.xclient.data.l[0] = on ? 1 : 0;       // _NET_WM_STATE_ADD, _NET_WM_STATE_REMOVE
    e.xclient.data.l[1] = (long)XInternAtom(w->dpy, "_NET_WM_STATE_FULLSCREEN", False);
    e.xclient.data.l[3] = 1;                // asked by an application
    XSendEvent(w->dpy, DefaultRootWindow(w->dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    XFlush(w->dpy);
}

void dai_window_tool_style(dai_window *w, int on) {
    if (!w || !w->dpy || !w->win) return;
    // _NET_WM_WINDOW_TYPE_UTILITY is the freedesktop way to say "this is a
    // tool palette": no task bar entry, kept above its owner. Setting the
    // override-redirect bit instead would take the window away from the
    // window manager entirely, which also takes away moving it with the
    // keyboard and putting it on another workspace.
    Atom type = XInternAtom(w->dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom util = XInternAtom(w->dpy, on ? "_NET_WM_WINDOW_TYPE_UTILITY"
                                       : "_NET_WM_WINDOW_TYPE_NORMAL", False);
    XChangeProperty(w->dpy, w->win, type, XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&util, 1);
    XFlush(w->dpy);
}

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

int dai_window_key_down(dai_window *w, uint32_t keysym) {
    return (w && w->keys.down(keysym)) ? 1 : 0;
}

// X11 selection ownership means answering SelectionRequest events from the
// event loop - that bridge is not built yet. Returning 0 keeps the editor's
// internal clipboard (which is what Windows had before the bridge too).
int dai_window_clipboard_set(dai_window *w, const char *utf8) { (void)w; (void)utf8; return 0; }
uint32_t dai_window_clipboard_get(dai_window *w, char *out, uint32_t max) {
    (void)w; if (out && max) out[0] = 0; return 0;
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
    if (!w || !w->dpy || !w->win) return 0;
    if ((on != 0) == w->captured) return 1;
    if (on) {
        XDefineCursor(w->dpy, w->win, blank_cursor_of(w));
        XGrabPointer(w->dpy, w->win, True,
                     ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                     GrabModeAsync, GrabModeAsync, w->win, w->blank_cursor, CurrentTime);
        int cx = (int)w->width / 2, cy = (int)w->height / 2;
        w->ignore_next_motion = true;
        XWarpPointer(w->dpy, None, w->win, 0, 0, 0, 0, cx, cy);
        w->mouse_x = cx; w->mouse_y = cy;
        w->cap_dx = w->cap_dy = 0;
        w->captured = true;
    } else {
        XUngrabPointer(w->dpy, CurrentTime);
        XUndefineCursor(w->dpy, w->win);
        w->captured = false;
        w->cursor_now = -1;                      // the next shape has to be set again
    }
    XFlush(w->dpy);
    return 1;
}

int dai_window_mouse_captured(dai_window *w) { return (w && w->captured) ? 1 : 0; }

void dai_window_mouse_delta(dai_window *w, int *dx, int *dy) {
    if (!w) { if (dx) *dx = 0; if (dy) *dy = 0; return; }
    if (dx) *dx = w->cap_dx;
    if (dy) *dy = w->cap_dy;
    w->cap_dx = w->cap_dy = 0;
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

uint32_t dai_window_dropped_files(dai_window *w, char *out, uint32_t max, int *x, int *y) {
    if (!w || !out || !max) return 0;
    out[0] = 0;
    if (!w->dropped_count) return 0;
    uint32_t n = w->dropped_len;
    if (n >= max) n = max - 1;
    std::memcpy(out, w->dropped, n);
    out[n] = 0;
    if (x) *x = w->drop_x;
    if (y) *y = w->drop_y;
    uint32_t c = w->dropped_count;
    w->dropped_len = 0; w->dropped_count = 0; w->dropped[0] = 0;
    return c;
}

int dai_window_double_click(dai_window *w) {
    if (!w) return 0;
    int v = w->dbl_click;
    w->dbl_click = 0;
    return v;
}

void dai_window_cursor(dai_window *w, int cursor) {
    if (!w || !w->dpy) return;
    if (cursor < 0 || cursor > DAI_CURSOR_NONE) cursor = 0;
    if (cursor == w->cursor_now) return;          // only talk to X when it changes
    w->cursor_now = cursor;
    if (cursor == DAI_CURSOR_NONE) { XDefineCursor(w->dpy, w->win, blank_cursor_of(w)); return; }
    if (!w->cursors[cursor]) {
        // X11 cursor font shapes: XC_left_ptr 68, XC_xterm 152, XC_sb_h_double_arrow
        // 108, XC_sb_v_double_arrow 116, XC_bottom_right_corner 14,
        // XC_bottom_left_corner 12, XC_hand2 60. Spelled as numbers so this
        // file does not need X11/cursorfont.h.
        static const unsigned int SHAPE[7] = { 68, 152, 108, 116, 14, 12, 60 };
        w->cursors[cursor] = XCreateFontCursor(w->dpy, SHAPE[cursor]);
    }
    XDefineCursor(w->dpy, w->win, w->cursors[cursor]);
}

void dai_window_size(dai_window *w, uint32_t *width, uint32_t *height) {
    if (!w) return;
    if (width) *width = w->width;
    if (height) *height = w->height;
}

} // namespace dai_x11

const WindowBackend kX11Window = DAI_WINDOW_BACKEND(dai_x11, "X11");
