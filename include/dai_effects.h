/* dai_effects.h - screen space effects and spot light shadows of the renderer.
 *
 * Bloom, light shafts, contact occlusion, traced reflections, spot light shadows, edge smoothing,
 * depth of field and night vision. Everything here works on linear scene light
 * BEFORE the one tone mapping pass; grain, vignette, aberration,
 * colour grade and scanlines work on the finished picture and live in dai_postfx.
 *
 * Off by default: until a host sets `enabled` the picture is the one the
 * renderer drew before these effects existed. Enabled, every effect left at
 * AUTO follows dai_render_quality(); naming a mode overrides the level.
 *
 *            occlusion  traced reflections spot shadows  antialias  bloom  light shafts
 *   LOW      -          -                  -             -          -      -
 *   MEDIUM   SSAO       -                  2             FXAA       yes    -
 *   HIGH     GTAO       -                  4             TAA        yes    yes
 *   ULTRA    GTAO       yes                4, finer      TAA        yes    yes
 *
 * Depth of field and night vision are a look, not a level: AUTO is off.
 */
#ifndef DAI_EFFECTS_H
#define DAI_EFFECTS_H

#include "daidalos.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Metres, of the full frame camera that focal lengths and `fstop` belong to. */
#define DAI_SENSOR_HEIGHT 0.024f

typedef enum dai_effect_switch {
    DAI_EFFECT_AUTO = 0,
    DAI_EFFECT_OFF,
    DAI_EFFECT_ON
} dai_effect_switch;

typedef enum dai_occlusion {
    DAI_OCCLUSION_AUTO = 0,
    DAI_OCCLUSION_OFF,
    DAI_OCCLUSION_SSAO,      /* sample hemisphere, cheap                       */
    DAI_OCCLUSION_GTAO       /* horizon search, darker and smoother corners    */
} dai_occlusion;

typedef enum dai_antialias {
    DAI_ANTIALIAS_AUTO = 0,
    DAI_ANTIALIAS_OFF,
    DAI_ANTIALIAS_FXAA,
    DAI_ANTIALIAS_TAA        /* FXAA, plus supersampling while the camera rests */
} dai_antialias;

/* From scene light to what a screen can show. */
typedef enum dai_tone_curve {
    DAI_TONE_AUTO = 0,       /* ACES                                           */
    DAI_TONE_ACES,           /* channel by channel: film-like contrast, very
                              * bright colours change their hue                */
    DAI_TONE_NEUTRAL,        /* Khronos PBR Neutral: colours keep their hue,
                              * midtones come out darker                       */
    DAI_TONE_FILM            /* AgX: as bright as ACES, but bright colours pale
                              * to white as on film                            */
} dai_tone_curve;

/* Light that surfaces throw on each other, computed while the game runs
 * (docs/LIGHTING.md). Without a graphics card of its own AUTO
 * means OFF. */
typedef enum dai_bounce_level {
    DAI_BOUNCE_AUTO = 0,
    DAI_BOUNCE_OFF,
    DAI_BOUNCE_MEDIUM,       /* probes 1 m apart                               */
    DAI_BOUNCE_HIGH          /* probes 0.75 m apart, more rays                 */
} dai_bounce_level;

/* With which share of the picture's lines the scene is drawn before it is magnified;
 * overlays always have all of them. AUTO: all, unless the host said that a player
 * watches (dai_render_realtime) and the GPU has no time for them. */
typedef enum dai_resolution {
    DAI_RESOLUTION_AUTO = 0,
    DAI_RESOLUTION_FULL,
    DAI_RESOLUTION_85,
    DAI_RESOLUTION_75,
    DAI_RESOLUTION_67,
    DAI_RESOLUTION_50
} dai_resolution;

typedef struct dai_effects {
    int   enabled;             /* 0 -> none of this runs                       */

    int   occlusion;           /* dai_occlusion                                */
    float occlusion_radius;    /* metres, 0 -> 0.5                             */
    float occlusion_strength;  /* 0 -> 1                                       */

    int   reflections;         /* dai_effect_switch: what is around, by rays   */
    float reflection_strength; /* 0 -> 1                                       */
    float reflection_rays;     /* per pixel and picture, 0 -> 1, up to 64: less
                                * noise at the full price, for films           */

    int   denoise;             /* dai_effect_switch: the grain of those rays is
                                * filtered out of a gathered picture (a film) */

    int   bounce;              /* dai_bounce_level                             */

    int   spot_shadows;        /* dai_effect_switch: spots nearest the camera  */
    int   antialias;           /* dai_antialias                                */

    int   bloom;               /* dai_effect_switch: glow around bright light  */
    float bloom_strength;      /* 0 -> 1, what a clean lens scatters           */
    float halation;            /* 0..1, how much redder that glow is on film: it
                                * comes back from behind the emulsion          */

    float motion_blur;         /* 0..1, how much of the time from one frame to
                                * the next the shutter is open: what moves is
                                * smeared over that part of its way, 0.5 as in
                                * a film camera (dai_render_motion)           */

    int   light_shafts;        /* dai_effect_switch: sun and lamps light the
                                * fog, which without them is evenly grey       */
    float shaft_strength;      /* 0 -> 1                                       */

    int   depth_of_field;      /* dai_effect_switch: blurs behind the focus    */
    float focus_distance;      /* metres that are sharp, 0 -> 3                */
    float focus_range;         /* metres until fully blurred, 0 -> 12          */
    float blur_size;           /* blur radius in 1/1000 of the height, 0 -> 6  */
    float fstop;               /* above 0 a real lens instead of the last two:
                                * sharp in one plane, near things blur as well,
                                * a long lens more than a wide one. As on a
                                * camera with a DAI_SENSOR_HEIGHT: 1.4 shallow,
                                * 4 usual, 11 nearly everything sharp          */

    /* The look laid over the finished picture (dai_postfx). Like depth of field
     * it is a choice, not a level: 0 is off. */
    float vignette;            /* 0..1, how dark the corners go                */
    float grain;               /* 0..1, film grain amplitude                   */
    float aberration;          /* 0..0.01, colour fringes towards the corners  */
    float lids;                /* 0..1, eyelids closing over the picture       */

    int   tone_curve;          /* dai_tone_curve                               */
    float night_vision;        /* 0..1, dark parts lose colour and turn blue   */

    /* Colour grade of the finished picture (dai_postfx). All are changes:
     * 0 leaves the picture alone, negative values go the other way. */
    float gamma;               /* -0.9..3, midtones: brightness to 1/(1+gamma) */
    float lift;                /* -1..1, raises or sinks the blacks            */
    float contrast;            /* -1..3, spread around the middle grey         */
    float saturation;          /* -1..3, -1 is black and white                 */
    float warmth;              /* -1..1, lamplight above 0, moonlight below    */
    float tint;                /* -1..1, magenta above 0, green below          */
    float split_tone;          /* -1..1, dark parts towards teal and bright ones
                                * towards orange; below 0 the other way round  */

    int   resolution;          /* dai_resolution                               */

    float lod_bias;            /* 0 -> 1, times dai_render_lod_bias(): half of it
                                * keeps every level of detail twice as far     */
} dai_effects;

/* What the renderer will do: no AUTO left, every 0 replaced by its default.
 * `quality` is a dai_quality. `fx` may be NULL (everything off). */
DAI_API dai_effects dai_effects_resolve(const dai_effects *fx, int quality);

/* One field by name, for scene files, scripts and the command line: "occlusion"
 * takes auto|off|ssao|gtao, "antialias" auto|off|fxaa|taa, "resolution"
 * auto|full|85|75|67|50, switches
 * auto|off|on, the rest a number. Setting anything but "enabled" also enables
 * the effects. Returns 0 and changes nothing when name or value is unknown. */
DAI_API int dai_effects_set(dai_effects *fx, const char *key, const char *value);
/* The field names in order, NULL past the end. */
DAI_API const char *dai_effects_key(uint32_t index);

/* "quality=high occlusion=gtao depth_of_field=on": pairs separated by spaces or
 * commas, later ones win. "quality=high" alone switches the effects of that
 * level on; `quality` keeps its value when the text does not name one. Returns 0
 * and writes a message to `err` when a pair is not understood; `fx` and
 * `quality` are then unchanged. */
DAI_API int dai_effects_parse(const char *text, dai_effects *fx, int *quality,
                              char *err, size_t err_size);

/* A look is a name for grade, grain, vignette and glow that belong together:
 * "look=lamplight" in dai_effects_parse() replaces all of them, and what the text
 * names after it changes single ones. NULL past the end. */
DAI_API const char *dai_look_name(uint32_t index);

/* "low", "medium", "high", "ultra" -> dai_quality, -1 when unknown. */
DAI_API int dai_quality_from_name(const char *name);

#ifdef __cplusplus
}
#endif

#endif
