// Per frame, per view uniforms. Mirrors FrameUBO in src/rhi_vulkan.hpp.
const int SKY_STOPS = 10;     // DAI_SKY_STOPS
const int WET_SPOTS = 16;     // DAI_WET_SPOTS
const int CASCADES = 3, LAMP_MAPS = 22;     // DAI_SHADOW_CASCADES, DAI_LAMP_MAPS

layout(set = 0, binding = 0) uniform Frame {
    mat4 viewproj;
    mat4 invviewproj;
    mat4 lightviewproj[3];
    vec4 cascade_split;   // view depth where each cascade ends, w = light count
    vec4 sun_dir;         // xyz, w = intensity
    vec4 sun_color;       // rgb, w = shadow texel size
    vec4 sky_color;       // rgb, w = ambient intensity
    vec4 ground_color;    // rgb, w = fog density
    vec4 fog_color;
    vec4 cam_pos;         // xyz, w = shadows enabled (2 = shadow debug)
    vec4 cam_right;       // xyz, w = height at which the view begins: in a mirrored one that of the water
    vec4 cam_up;
    vec4 quality;         // x = shadow filter radius, y = water ray march steps,
                          // z = 1 when a planar reflection was rendered, w = which of the noise patterns to use
    mat4 lamp_viewproj[LAMP_MAPS];
    vec4 lamp_texel[LAMP_MAPS];     // x = shadow texel size at one metre
    vec4 probe_origin;        // corner of the probe volume, w = 1 when there is one
    vec4 probe_scale;         // metres to 0..1 across it, w = metres between probes
    vec4 reflections;         // x = reflection probes, y = their roughest level, z = 1 while one is taken
    vec4 sky_picture;         // x = brightness (0 = painted), y = turn in rounds, z = the sun is brighter, 0 = none
    vec4 ground_fog;          // x = density at y = 0, y = 1 / metres in which it falls to a third
    mat4 rain_viewproj;       // straight down
    vec4 weather;             // x = wetness, y = rain, z = seconds, w = exposure
    mat4 reproject;           // clip space of this frame -> clip space of the last one
    vec4 rays;                // x = strength of traced reflections, y = 1 when there is a sky,
                              // z = metres a pixel is wide at one metre, w = rays per pixel and picture
    // include/dai_air.h, read with AIR only
    vec4 haze;                // rgb, w = density at height 0
    vec4 haze_sunward;        // rgb towards the bright horizon, w = 1 / metres in which it falls to a third
    vec4 haze_from;           // xyz = that direction, w = cosine at which its colour begins
    vec4 mist;                // x = level of the ground fog, y = how much it lies in banks, z = 1 / their size
    vec4 mist_drift;          // xy = metres moved along x and z, z = how far the banks have changed
    // dai_render_painted_sky(), read with PAINTED_SKY only
    vec4 sky_sunward[SKY_STOPS];    // rgb, w = sine of the height above the horizon
    vec4 sky_away[SKY_STOPS];
    vec4 sky_glow;            // xz = towards the bright horizon, y, w = cosines at which it begins and is full
    vec4 sky_stars;           // x = brightness, y = height where they begin, z = 1 / height in which they reach it,
                              // w = cover of heaped clouds
    vec4 cloud_low;           // rgb of clouds at the height w
    vec4 cloud_high;
    vec4 cloud_shape;         // x = cover, yz = where the wind has moved them, w = how far they have changed
    vec4 kept_sky;            // read with KEPT_SKY only: x, y = pictures shown, z = share of the second
    vec4 kept_moved;          // how far the wind has moved the clouds since: xy = the first, zw = the second
    mat4 smoke_viewproj;      // read with SMOKE_SHADOW only, see include/smoke_shadow.glsl
    // include/dai_storm.h
    vec4 rain_wind;           // xy = metres per second the rain is blown along x and z, zw = metres it has been
    vec4 lightning;           // xyz = towards the strike, w = light it throws on the clouds, 0 = none
    vec4 lightning_bolt;      // x = brightness of the bolt itself, y = number that shapes it
    vec4 wet_spot[WET_SPOTS]; // xyz = middle, w = radius, 0 = no more of them
    vec4 wet_much[WET_SPOTS / 4];       // 0..1, one number per spot
    mat4 seen_now;            // world to clip space for this frame and the last one, without the part of a
    mat4 seen_before;         // pixel and the spot of the lens each has of its own
    mat4 seen_earlier;        // a streak of rain ago
    vec4 shutter;             // for what is drawn smeared: 1 / seconds since x = seen_before, z = seen_earlier;
                              // y = seconds it is open, 0 = drawn as at one moment
                              // w = the part of its picture that this frame is: 1 alone, 1 / frames when gathered
} F;

// The frames of a gathered picture take that many times the samples of one alone, together:
// with F.quality.w in their noise the others look at what lies between.
const float SAMPLES_TOGETHER = 2.0;
int samples_here(int alone, int least) {
    return max(int(ceil(float(alone) * min(SAMPLES_TOGETHER * F.shutter.w, 1.0))), least);
}

// Every depth only pass has a number: the sun's cascades first, then the lamps,
// then what is open to the rain.
mat4 shadow_view_matrix(int view) {
    if (view == CASCADES + LAMP_MAPS) return F.rain_viewproj;
    return view < CASCADES ? F.lightviewproj[view] : F.lamp_viewproj[view - CASCADES];
}
