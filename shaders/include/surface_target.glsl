// Optional second attachment of the scene pass, read by the floor reflections:
// world normal, and 1 - reflectance. Inverted so that the same blending works
// for everything: transparent draws writing 0,0,0,0 leave it alone, and the
// water writing alpha 1 marks itself as "not reflecting here".
// Needs include/lighting.glsl first. Without the attachment writes go nowhere.
layout(location = 1) out vec4 outSurface;
layout(constant_id = 1) const bool SURFACE_TARGET = false;  // set per pipeline, see ScenePassBits

// Screen reflections are sharp. A rougher surface keeps its blurred probe:
// single sharp hits of a lamp or a window would glitter on it.
const float MIRROR_LIKE = 0.1, BLURRED = 0.25;

void write_surface(Surface s) {
    if (!SURFACE_TARGET) return;
    if (s.transparency > 0.0) { outSurface = vec4(0.0); return; }
    vec3 V = normalize(F.cam_pos.xyz - s.world);
    float f0 = mix(0.04, dot(s.albedo, vec3(0.2126, 0.7152, 0.0722)), s.metallic);
    float facing = max(dot(s.normal, V), 0.0);
    float gloss = 1.0 - smoothstep(MIRROR_LIKE, BLURRED, s.roughness);
    float reflectance = (f0 + (1.0 - f0) * pow(1.0 - facing, 5.0)) * gloss;
    outSurface = vec4(s.normal * 0.5 + 0.5, 1.0 - reflectance);
}
