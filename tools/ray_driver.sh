#!/bin/bash
# tools/ray_driver.sh - a software graphics driver that has ray units, for the tests.
#
#   eval "$(tools/ray_driver.sh)"     # what runs after this in the shell draws with it
#
# The driver of a server is usually too old for VK_KHR_ray_query (Mesa before 24.1), and
# then nothing would test what every newer graphics card does. This one is unpacked into
# the cache and used only by who asks for it; the installed driver stays as it is.
set -euo pipefail

VERSION=25.0.7-2
HOME_DIR=${XDG_CACHE_HOME:-$HOME/.cache}/daidalos/ray-driver-$VERSION
# a snapshot never changes, a mirror drops old versions
MIRROR=https://snapshot.debian.org/archive/debian/20250901T000000Z/pool/main
PACKAGES="
3899f1800424c60a05df5d6913076a526ca8fdbabec43672cd397563d1ca3263 m/mesa/mesa-vulkan-drivers_25.0.7-2~bpo12+1_amd64.deb
9cc2f341964286295124a32d3625edb76730500625e54a1e682761f883064d7b libd/libdrm/libdrm2_2.4.123-1~bpo12+1_amd64.deb
334e2ae389af0e9cb607c2ccfbbf7ae9feb34131ff998550baeffeeae6cda296 libd/libdrm/libdrm-amdgpu1_2.4.123-1~bpo12+1_amd64.deb
"

fetch() {
    local into=$1 sum path
    while read -r sum path; do
        [ -n "$sum" ] || continue
        curl -fsSL --retry 3 --max-time 180 -o "$into/package.deb" "$MIRROR/$path"
        echo "$sum  $into/package.deb" | sha256sum -c --quiet - >&2
        dpkg-deb -x "$into/package.deb" "$into/root"
        rm "$into/package.deb"
    done <<< "$PACKAGES"
}

describe() {
    local libraries=$1
    printf '{ "file_format_version": "1.0.0", "ICD": { "api_version": "1.4.305", "library_path": "%s" } }\n' \
        "$libraries/libvulkan_lvp.so"
}

if [ ! -f "$HOME_DIR/driver.json" ]; then
    mkdir -p "$(dirname "$HOME_DIR")"
    part=$(mktemp -d "$HOME_DIR.XXXXXX")
    trap 'rm -rf "$part"' EXIT
    fetch "$part"
    describe "$HOME_DIR/root/usr/lib/x86_64-linux-gnu" > "$part/driver.json"
    # whole or not at all; another run may have been faster
    mv -T "$part" "$HOME_DIR" 2>/dev/null || [ -f "$HOME_DIR/driver.json" ]
fi
echo "export VK_ICD_FILENAMES='$HOME_DIR/driver.json' LD_LIBRARY_PATH='$HOME_DIR/root/usr/lib/x86_64-linux-gnu'"
