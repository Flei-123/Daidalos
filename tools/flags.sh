# Compiler flags of the engine, the same for every system and every part: a game that is
# built without vector code, or rounds differently, on one of them is slower or plays out
# differently there. Sourced by build.sh, build_win.sh and tools/build_runtime.sh.
ARCH="-mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma -mfpmath=sse"
FLAGS="-std=c++17 -O3 -fno-rtti -fno-exceptions -ffp-contract=fast -pthread -Wall -Wno-unused-parameter"
# The mingw compiler lays 32 byte vectors on a stack that Windows only aligns to 16.
WINDOWS_ARCH="$ARCH -Wa,-muse-unaligned-vector-move"
WINDOWS_FLAGS="$FLAGS -Wno-unused-function -DUNICODE -D_UNICODE"
