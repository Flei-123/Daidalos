// Pictures of the surroundings, one per box (docs/LIGHTING.md), blurred by
// roughness from one level to the next. Needs include/frame.glsl first.

layout(set = 0, binding = 9) uniform samplerCubeArray uReflections;
struct ReflectionProbe {
    vec4 center;
    vec4 axis[3];       // the box's axes in the world, w = half its size along them
};
layout(std430, set = 0, binding = 10) readonly buffer ReflectionProbes { ReflectionProbe items[]; } gProbes;

const float PROBE_FADE = 0.1;       // metres around a box in which it still counts

// Radiance arriving at `world` from around `dir`; a = how much of it is known.
vec4 probe_reflection(vec3 world, vec3 dir, float roughness) {
    vec4 found = vec4(0.0);
    float level = roughness * F.reflections.y;
    for (int i = 0; i < int(F.reflections.x) && found.a < 0.99; ++i) {
        ReflectionProbe p = gProbes.items[i];
        mat3 axes = mat3(p.axis[0].xyz, p.axis[1].xyz, p.axis[2].xyz);
        vec3 half_size = vec3(p.axis[0].w, p.axis[1].w, p.axis[2].w);
        vec3 at = (world - p.center.xyz) * axes;
        vec3 beyond = max(abs(at) - half_size, 0.0);
        float weight = clamp(1.0 - max(max(beyond.x, beyond.y), beyond.z) / PROBE_FADE, 0.0, 1.0) * (1.0 - found.a);
        if (weight <= 0.0) continue;
        // where the ray meets the box is where the picture has to be looked up
        vec3 way = dir * axes;
        vec3 steep = mix(way, vec3(1e-6), lessThan(abs(way), vec3(1e-6)));
        vec3 room = (sign(steep) * half_size - at) / steep;
        vec3 seen = axes * (at + way * max(min(min(room.x, room.y), room.z), 0.0));
        found += vec4(textureLod(uReflections, vec4(seen, float(i)), level).rgb, 1.0) * weight;
    }
    return found;
}
