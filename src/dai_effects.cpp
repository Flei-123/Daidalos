// Names, defaults and quality levels of the renderer's effects. No renderer in
// here, so tools and tests can ask what a level means without a GPU.

#include "dai_effects.h"
#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

const char *const kSwitchNames[] = { "auto", "off", "on", nullptr };
const char *const kOcclusionNames[] = { "auto", "off", "ssao", "gtao", nullptr };
const char *const kBounceNames[] = { "auto", "off", "medium", "high", nullptr };
const char *const kAntialiasNames[] = { "auto", "off", "fxaa", "taa", nullptr };
const char *const kResolutionNames[] = { "auto", "full", "85", "75", "67", "50", nullptr };
const char *const kToneNames[] = { "auto", "aces", "neutral", "film", nullptr };
const char *const kBoolNames[] = { "off", "on", nullptr };
const char *const kQualityNames[] = { "low", "medium", "high", "ultra", nullptr };

struct Field {
    const char *key;
    const char *const *names;   // null = a number
    int dai_effects::*choice;
    float dai_effects::*number;
    float lowest = 0.0f;        // grade values are changes and go below zero
};

const Field kFields[] = {
    { "enabled", kBoolNames, &dai_effects::enabled, nullptr },
    { "occlusion", kOcclusionNames, &dai_effects::occlusion, nullptr },
    { "occlusion_radius", nullptr, nullptr, &dai_effects::occlusion_radius },
    { "occlusion_strength", nullptr, nullptr, &dai_effects::occlusion_strength },
    { "reflections", kSwitchNames, &dai_effects::reflections, nullptr },
    { "reflection_strength", nullptr, nullptr, &dai_effects::reflection_strength },
    { "reflection_rays", nullptr, nullptr, &dai_effects::reflection_rays },
    { "denoise", kSwitchNames, &dai_effects::denoise, nullptr },
    { "bounce", kBounceNames, &dai_effects::bounce, nullptr },
    { "spot_shadows", kSwitchNames, &dai_effects::spot_shadows, nullptr },
    { "antialias", kAntialiasNames, &dai_effects::antialias, nullptr },
    { "bloom", kSwitchNames, &dai_effects::bloom, nullptr },
    { "bloom_strength", nullptr, nullptr, &dai_effects::bloom_strength },
    { "halation", nullptr, nullptr, &dai_effects::halation },
    { "motion_blur", nullptr, nullptr, &dai_effects::motion_blur },
    { "light_shafts", kSwitchNames, &dai_effects::light_shafts, nullptr },
    { "shaft_strength", nullptr, nullptr, &dai_effects::shaft_strength },
    { "depth_of_field", kSwitchNames, &dai_effects::depth_of_field, nullptr },
    { "focus_distance", nullptr, nullptr, &dai_effects::focus_distance },
    { "focus_range", nullptr, nullptr, &dai_effects::focus_range },
    { "fstop", nullptr, nullptr, &dai_effects::fstop },
    { "blur_size", nullptr, nullptr, &dai_effects::blur_size },
    { "tone_curve", kToneNames, &dai_effects::tone_curve, nullptr },
    { "night_vision", nullptr, nullptr, &dai_effects::night_vision },
    { "vignette", nullptr, nullptr, &dai_effects::vignette },
    { "grain", nullptr, nullptr, &dai_effects::grain },
    { "aberration", nullptr, nullptr, &dai_effects::aberration },
    { "lids", nullptr, nullptr, &dai_effects::lids },
    { "gamma", nullptr, nullptr, &dai_effects::gamma, -0.9f },
    { "lift", nullptr, nullptr, &dai_effects::lift, -1.0f },
    { "contrast", nullptr, nullptr, &dai_effects::contrast, -1.0f },
    { "saturation", nullptr, nullptr, &dai_effects::saturation, -1.0f },
    { "warmth", nullptr, nullptr, &dai_effects::warmth, -1.0f },
    { "tint", nullptr, nullptr, &dai_effects::tint, -1.0f },
    { "split_tone", nullptr, nullptr, &dai_effects::split_tone, -1.0f },
    { "resolution", kResolutionNames, &dai_effects::resolution, nullptr },
    { "lod_bias", nullptr, nullptr, &dai_effects::lod_bias },
};
struct Look { const char *name, *text; };
// What they are for: docs/POSTFX.md.
const Look kLooks[] = {
    { "plain", "" },
    { "cinema", "tone_curve=film contrast=0.08 grain=0.02 vignette=0.2 bloom_strength=1.3 halation=0.4" },
    { "lamplight", "tone_curve=film warmth=0.35 contrast=0.12 saturation=-0.08 grain=0.035 vignette=0.25 bloom_strength=1.6 "
                   "halation=0.7" },
    { "blockbuster", "tone_curve=film split_tone=0.45 contrast=0.16 saturation=0.1 grain=0.015 vignette=0.25 bloom_strength=1.4 "
                     "halation=0.3" },
    { "horror", "tone_curve=film contrast=0.18 saturation=-0.38 warmth=-0.2 tint=-0.12 grain=0.05 vignette=0.5 "
                "bloom_strength=1.2 halation=0.3" },
    { "nature", "tone_curve=film contrast=0.06 saturation=0.12 warmth=0.08 grain=0.01 vignette=0.12 bloom_strength=1.1 "
                "halation=0.15" },
    { "product", "tone_curve=neutral contrast=0.05 saturation=0.08 vignette=0.1 bloom_strength=0.8" },
    { "dream", "tone_curve=film gamma=0.12 lift=0.05 contrast=-0.05 saturation=-0.08 warmth=0.12 grain=0.02 vignette=0.15 "
               "bloom_strength=3 halation=0.6" },
    { "noir", "tone_curve=film saturation=-1 contrast=0.28 grain=0.05 vignette=0.45 bloom_strength=1.6" },
};
const uint32_t kLookCount = sizeof(kLooks) / sizeof(kLooks[0]);

const float kMostRays = 64.0f;      // a picture must not keep the graphics card busy for seconds
const uint32_t kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

int index_of(const char *const *names, const char *value) {
    for (int i = 0; names[i]; ++i)
        if (!std::strcmp(names[i], value)) return i;
    return -1;
}

bool parse_number(const char *text, float lowest, float *out) {
    char *end = nullptr;
    const float v = std::strtof(text, &end);
    if (end == text || *end || !std::isfinite(v) || v < lowest) return false;
    *out = v;
    return true;
}

bool wear_look(const char *name, dai_effects *fx) {
    for (const Look &look : kLooks) {
        if (std::strcmp(look.name, name)) continue;
        fx->tone_curve = DAI_TONE_AUTO;
        for (float dai_effects::*part : { &dai_effects::vignette, &dai_effects::grain, &dai_effects::aberration, &dai_effects::gamma,
                                          &dai_effects::lift, &dai_effects::contrast, &dai_effects::saturation, &dai_effects::warmth,
                                          &dai_effects::tint, &dai_effects::split_tone, &dai_effects::bloom_strength,
                                          &dai_effects::halation })
            fx->*part = 0;
        return dai_effects_parse(look.text, fx, nullptr, nullptr, 0) != 0;
    }
    return false;
}

void choose(int *mode, int automatic) {
    if (*mode == DAI_EFFECT_AUTO) *mode = automatic;
}

void fill(float *value, float fallback) {
    if (*value <= 0.0f) *value = fallback;
}

} // namespace

extern "C" {

dai_effects dai_effects_resolve(const dai_effects *fx, int quality) {
    dai_effects out{};
    const bool on = fx && fx->enabled;
    if (on) out = *fx;
    const bool medium = on && quality >= DAI_QUALITY_MEDIUM;
    const bool high = on && quality >= DAI_QUALITY_HIGH;
    const bool ultra = on && quality >= DAI_QUALITY_ULTRA;
    choose(&out.occlusion, high ? DAI_OCCLUSION_GTAO : medium ? DAI_OCCLUSION_SSAO : DAI_OCCLUSION_OFF);
    choose(&out.reflections, ultra ? DAI_EFFECT_ON : DAI_EFFECT_OFF);
    choose(&out.denoise, on ? DAI_EFFECT_ON : DAI_EFFECT_OFF);
    choose(&out.bounce, ultra ? DAI_BOUNCE_HIGH : high ? DAI_BOUNCE_MEDIUM : DAI_BOUNCE_OFF);
    choose(&out.spot_shadows, medium ? DAI_EFFECT_ON : DAI_EFFECT_OFF);
    choose(&out.antialias, high ? DAI_ANTIALIAS_TAA : medium ? DAI_ANTIALIAS_FXAA : DAI_ANTIALIAS_OFF);
    choose(&out.bloom, medium ? DAI_EFFECT_ON : DAI_EFFECT_OFF);
    choose(&out.light_shafts, high ? DAI_EFFECT_ON : DAI_EFFECT_OFF);
    choose(&out.depth_of_field, DAI_EFFECT_OFF);
    choose(&out.tone_curve, DAI_TONE_ACES);
    fill(&out.occlusion_radius, 0.5f);
    fill(&out.occlusion_strength, 1.0f);
    fill(&out.reflection_strength, 1.0f);
    fill(&out.reflection_rays, 1.0f);
    out.reflection_rays = std::fmin(std::ceil(out.reflection_rays), kMostRays);
    fill(&out.bloom_strength, 1.0f);
    fill(&out.shaft_strength, 1.0f);
    fill(&out.focus_distance, 3.0f);
    fill(&out.focus_range, 12.0f);
    fill(&out.blur_size, 6.0f);
    fill(&out.lod_bias, 1.0f);
    out.night_vision = std::fmin(out.night_vision, 1.0f);
    out.warmth = std::fmin(out.warmth, 1.0f);
    out.tint = std::fmin(out.tint, 1.0f);
    out.split_tone = std::fmin(out.split_tone, 1.0f);
    out.halation = std::fmin(out.halation, 1.0f);
    out.motion_blur = std::fmin(out.motion_blur, 1.0f);
    return out;
}

int dai_effects_set(dai_effects *fx, const char *key, const char *value) {
    if (!fx || !key || !value) return 0;
    for (const Field &f : kFields) {
        if (std::strcmp(f.key, key)) continue;
        if (f.names) {
            const int choice = index_of(f.names, value);
            if (choice < 0) return 0;
            fx->*f.choice = choice;
        } else if (!parse_number(value, f.lowest, &(fx->*f.number))) {
            return 0;
        }
        if (f.choice != &dai_effects::enabled) fx->enabled = 1;
        return 1;
    }
    return 0;
}

const char *dai_effects_key(uint32_t index) { return index < kFieldCount ? kFields[index].key : nullptr; }

const char *dai_look_name(uint32_t index) { return index < kLookCount ? kLooks[index].name : nullptr; }

int dai_quality_from_name(const char *name) { return name ? index_of(kQualityNames, name) : -1; }

int dai_effects_parse(const char *text, dai_effects *fx, int *quality, char *err, size_t err_size) {
    if (!text || !fx) return 0;
    dai_effects parsed = *fx;
    int level = quality ? *quality : DAI_QUALITY_MEDIUM;
    const char *const separators = " ,\t\r\n";
    for (const char *at = text + std::strspn(text, separators); *at; at += std::strspn(at, separators)) {
        const std::string pair(at, std::strcspn(at, separators));
        at += pair.size();
        const size_t eq = pair.find('=');
        const std::string key = pair.substr(0, eq), value = eq == std::string::npos ? "" : pair.substr(eq + 1);
        bool ok;
        if (key == "quality") {
            const int named = dai_quality_from_name(value.c_str());
            ok = named >= 0;
            if (ok) { level = named; parsed.enabled = 1; }
        } else if (key == "look") {
            ok = wear_look(value.c_str(), &parsed);
            if (ok) parsed.enabled = 1;
        } else {
            ok = dai_effects_set(&parsed, key.c_str(), value.c_str()) != 0;
        }
        if (!ok) {
            if (err && err_size) std::snprintf(err, err_size, "effect not understood: '%s'", pair.c_str());
            return 0;
        }
    }
    *fx = parsed;
    if (quality) *quality = level;
    return 1;
}

} // extern "C"
