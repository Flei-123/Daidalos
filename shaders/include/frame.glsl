// Per frame, per view uniforms. Mirrors FrameUBO in src/rhi_vulkan.hpp.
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
    vec4 cam_right;
    vec4 cam_up;
    vec4 quality;         // x = shadow filter radius, y = water ray march steps,
                          // z = 1 when a planar reflection was rendered, w = which of the noise patterns to use
    mat4 spot_viewproj[4];    // one per spot light shadow map
    vec4 spot_texel;          // per map: shadow texel size at one metre
    vec4 probe_origin;        // corner of the probe volume, w = 1 when there is one
    vec4 probe_scale;         // metres to 0..1 across it, w = metres between probes
    vec4 reflections;         // x = reflection probes, y = their roughest level, z = 1 while one is taken
    vec4 sky_picture;         // x = brightness (0 = painted), y = turn in rounds, z = the sun is brighter, 0 = none
    vec4 ground_fog;          // x = density at y = 0, y = 1 / metres in which it falls to a third
    mat4 rain_viewproj;       // straight down
    vec4 weather;             // x = wetness, y = rain, z = seconds
    mat4 reproject;           // clip space of this frame -> clip space of the last one
    vec4 rays;                // x = strength of traced reflections (0 = off), y = 1 when there is a sky,
                              // z = metres a pixel is wide at one metre, w = rays per pixel and picture
} F;

// Every depth only pass has a number: the sun's cascades first, then the spots,
// then what is open to the rain.
mat4 shadow_view_matrix(int view) {
    if (view == 7) return F.rain_viewproj;
    return view < 3 ? F.lightviewproj[view] : F.spot_viewproj[view - 3];
}
