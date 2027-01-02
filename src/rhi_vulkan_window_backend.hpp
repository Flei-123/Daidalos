// One Linux window system as a table of calls, so that a single binary can carry
// several and pick one when the window opens.
#ifndef DAI_RHI_VULKAN_WINDOW_BACKEND_HPP
#define DAI_RHI_VULKAN_WINDOW_BACKEND_HPP

#include "dai_render.h"

struct WindowBackend {
    const char *name;
    void *(*open)(dai_renderer *, const char *, uint32_t, uint32_t, char *, size_t);
    void (*close)(void *);
    void (*keep_open)(void *);
    int (*poll)(void *);
    dai_result (*present)(void *);
    int (*key_down)(void *, uint32_t);
    uint32_t (*text)(void *, uint32_t *, uint32_t);
    int (*clipboard_set)(void *, const char *);
    uint32_t (*clipboard_get)(void *, char *, uint32_t);
    uint32_t (*pick_file)(void *, const char *, const char *, char *, uint32_t);
    float (*wheel)(void *);
    int (*mouse)(void *, int *, int *, uint32_t *);
    int (*mouse_capture)(void *, int);
    int (*mouse_captured)(void *);
    void (*mouse_delta)(void *, int *, int *);
    void (*cursor)(void *, int);
    float (*dpi_scale)(void *);
    void (*caption_color)(void *, uint32_t);
    int (*double_click)(void *);
    uint32_t (*dropped_files)(void *, char *, uint32_t, int *, int *);
    void (*source_rect)(void *, int, int, int, int);
    int (*move)(void *, int, int);
    int (*position)(void *, int *, int *);
    void (*resize)(void *, uint32_t, uint32_t);
    void (*fullscreen)(void *, int);
    void (*tool_style)(void *, int);
    void (*size)(void *, uint32_t *, uint32_t *);
};

// Casts the table's untyped window back to the backend's own window type.
template <auto Call> struct WindowCall;
template <class R, class W, class... A, R (*Call)(W *, A...)> struct WindowCall<Call> {
    static R erased(void *window, A... args) { return Call(static_cast<W *>(window), args...); }
};

template <auto Open> struct WindowOpen;
template <class W, class... A, W *(*Open)(A...)> struct WindowOpen<Open> {
    static void *erased(A... args) { return Open(args...); }
};

// A backend that lacks one of the calls fails to compile here.
#define DAI_WINDOW_BACKEND(ns, label)                                   \
    { label,                                                            \
      &WindowOpen<&ns::dai_window_open>::erased,                        \
      &WindowCall<&ns::dai_window_close>::erased,                       \
      &WindowCall<&ns::dai_window_keep_open>::erased,                   \
      &WindowCall<&ns::dai_window_poll>::erased,                        \
      &WindowCall<&ns::dai_window_present>::erased,                     \
      &WindowCall<&ns::dai_window_key_down>::erased,                    \
      &WindowCall<&ns::dai_window_text>::erased,                        \
      &WindowCall<&ns::dai_window_clipboard_set>::erased,               \
      &WindowCall<&ns::dai_window_clipboard_get>::erased,               \
      &WindowCall<&ns::dai_window_pick_file>::erased,                   \
      &WindowCall<&ns::dai_window_wheel>::erased,                       \
      &WindowCall<&ns::dai_window_mouse>::erased,                       \
      &WindowCall<&ns::dai_window_mouse_capture>::erased,               \
      &WindowCall<&ns::dai_window_mouse_captured>::erased,              \
      &WindowCall<&ns::dai_window_mouse_delta>::erased,                 \
      &WindowCall<&ns::dai_window_cursor>::erased,                      \
      &WindowCall<&ns::dai_window_dpi_scale>::erased,                   \
      &WindowCall<&ns::dai_window_caption_color>::erased,               \
      &WindowCall<&ns::dai_window_double_click>::erased,                \
      &WindowCall<&ns::dai_window_dropped_files>::erased,               \
      &WindowCall<&ns::dai_window_source_rect>::erased,                 \
      &WindowCall<&ns::dai_window_move>::erased,                        \
      &WindowCall<&ns::dai_window_position>::erased,                    \
      &WindowCall<&ns::dai_window_resize>::erased,                      \
      &WindowCall<&ns::dai_window_fullscreen>::erased,                  \
      &WindowCall<&ns::dai_window_tool_style>::erased,                  \
      &WindowCall<&ns::dai_window_size>::erased }

extern const WindowBackend kX11Window;
extern const WindowBackend kWaylandWindow;

#endif
