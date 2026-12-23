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
                          // z = 1 when a planar reflection was rendered
} F;
