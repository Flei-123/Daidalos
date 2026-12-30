#include "hitbox_file.hpp"

#include "dai_vfs.h"

#include <cstdio>
#include <sstream>

namespace daigame {

std::string hitbox_text(const std::vector<dai_compound_part> &parts) {
    std::string out = "daidalos-hitbox 1\n";
    char line[192];
    for (const dai_compound_part &p : parts) {
        std::snprintf(line, sizeof(line), "%d %.4f %.4f %.4f %.4f %.4f %.4f\n", p.shape, p.half_extent.x,
                      p.half_extent.y, p.half_extent.z, p.offset.x, p.offset.y, p.offset.z);
        out += line;
    }
    return out;
}

std::vector<dai_compound_part> parse_hitbox(const std::string &text) {
    std::istringstream in(text);
    std::string magic;
    int version = 0;
    if (!(in >> magic >> version) || magic != "daidalos-hitbox" || version != 1) return {};
    std::vector<dai_compound_part> parts;
    dai_compound_part p{};
    p.rotation = { 0, 0, 0, 1 };
    while (parts.size() < DAI_MAX_PARTS &&
           in >> p.shape >> p.half_extent.x >> p.half_extent.y >> p.half_extent.z >> p.offset.x >> p.offset.y >> p.offset.z)
        parts.push_back(p);
    return parts;
}

std::vector<dai_compound_part> asset_hitbox(const std::string &asset) {
    // "x.glb#name" shows a piece of a file: the whole file's hitbox would lie.
    if (asset.empty() || asset.find('#') != std::string::npos) return {};
    size_t size = 0;
    void *bytes = dai_vfs_read(("assets/" + asset + HITBOX_SUFFIX).c_str(), &size);
    if (!bytes) return {};
    const std::string text((const char *)bytes, size);
    dai_vfs_free(bytes);
    return parse_hitbox(text);
}

uint32_t resolve_hitbox(const char *asset, dai_compound_part *out, uint32_t max, void *) {
    const std::vector<dai_compound_part> parts = asset_hitbox(asset);
    for (size_t i = 0; i < parts.size() && i < max; ++i) out[i] = parts[i];
    return (uint32_t)parts.size();
}

}  // namespace daigame
