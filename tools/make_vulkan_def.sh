#!/bin/bash
# Rebuilds thirdparty/win/vulkan-1.def from the Vulkan headers and the calls the
# engine actually makes. With --check it changes nothing and fails on a call the
# list lacks (the gate in build.sh).
#
# Windows has no libvulkan.so to link against; it has vulkan-1.dll, which the
# graphics driver installs into System32. mingw can link against a DLL through
# an import library, and an import library can be generated from a list of
# names - no Vulkan SDK, no 250 MB download, nothing for a user to install.
#
# Only the functions the engine calls are listed. The loader does not export
# every extension entry point, so importing the whole header would produce a
# binary that refuses to start the moment one of them is referenced.
set -e
cd "$(dirname "$0")/.."
DEF=thirdparty/win/vulkan-1.def

# What stands in quotes is asked for by name at run time, the loader need not export it.
called() {
    comm -12 \
        <(grep -ohE "VKAPI_CALL vk[A-Za-z0-9]+" /usr/include/vulkan/vulkan_core.h | awk '{print $2}' | sort -u) \
        <(cat src/*.cpp src/*.hpp | sed 's/"[^"]*"//g' | grep -oE "\bvk[A-Z][A-Za-z0-9]*" | sort -u)
}

if [ "${1:-}" = "--check" ]; then
    MISSING=$(comm -23 <(called) <(grep "^vk" "$DEF" | sort -u))
    [ -z "$MISSING" ] || { echo "   !! run tools/make_vulkan_def.sh, missing: $MISSING"; exit 1; }
    exit 0
fi

NEW=$(mktemp)
{ sed -n '1,/^EXPORTS$/p' "$DEF"
  called
  echo vkCreateWin32SurfaceKHR
  echo vkGetPhysicalDeviceWin32PresentationSupportKHR
} > "$NEW"
mv "$NEW" "$DEF"
chmod 644 "$DEF"
echo "$(grep -c . "$DEF") lines"
