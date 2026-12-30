// The named surfaces. One table: scenes, scripts, the editor and agents all
// pick from it.
#include "daidalos.h"

#include <cstring>

namespace {

struct Preset {
    const char *name;
    dai_surface surface;   // static, kinetic, rolling, tyre grip
};

const Preset kPresets[] = {
    { "asphalt", { 0.90f, 0.75f, 0.000f, 1.00f } },
    { "gravel",  { 0.60f, 0.50f, 0.030f, 0.65f } },
    { "grass",   { 0.45f, 0.35f, 0.060f, 0.50f } },
    { "wet",     { 0.50f, 0.35f, 0.005f, 0.65f } },
    { "snow",    { 0.30f, 0.20f, 0.040f, 0.25f } },
    { "sand",    { 0.55f, 0.45f, 0.150f, 0.50f } },
    { "ice",     { 0.10f, 0.05f, 0.000f, 0.12f } },
};

constexpr uint32_t kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);

}  // namespace

int dai_surface_preset(const char *name, dai_surface *out) {
    if (!name || !out) return 0;
    for (const Preset &p : kPresets)
        if (!std::strcmp(p.name, name)) { *out = p.surface; return 1; }
    return 0;
}

uint32_t dai_surface_count(void) { return kPresetCount; }

const char *dai_surface_name(uint32_t index) { return index < kPresetCount ? kPresets[index].name : nullptr; }
