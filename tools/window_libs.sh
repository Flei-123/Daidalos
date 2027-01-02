# Sourced by the build scripts: which Linux window systems this machine can
# build, as source groups (tools/sources.txt), compile flags and link libraries.
# Every backend found goes into the same binary; DAI_WINDOW=none builds headless.
WINDOW_GROUPS=""
WINDOW_DEFS=""
WINDOW_LIBS=""
if [ "${DAI_WINDOW:-auto}" != "none" ]; then
    if [ -f /usr/include/X11/Xlib.h ]; then
        WINDOW_GROUPS="window_x11"
        WINDOW_DEFS="-DDAI_HAS_X11"
        WINDOW_LIBS="-lX11"
    fi
    if [ -f /usr/include/wayland-client.h ] && [ -f /usr/include/xkbcommon/xkbcommon.h ]; then
        WINDOW_GROUPS="$WINDOW_GROUPS window_wayland"
        WINDOW_DEFS="$WINDOW_DEFS -DDAI_HAS_WAYLAND"
        WINDOW_LIBS="$WINDOW_LIBS -lwayland-client -lxkbcommon"
    fi
    [ -n "$WINDOW_GROUPS" ] && WINDOW_GROUPS="$WINDOW_GROUPS window_linux"
fi
