const float NO_SURFACE = 1e6, LIGHT_ALL_ROUND = 0.35;

float solid_after(vec3 eye, vec3 ray) {
    if (!OVER_SCENE) return NO_SURFACE;
    float depth = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
    vec3 forward = cross(F.cam_up.xyz, F.cam_right.xyz);
    float seen = dot(world_at(gl_FragCoord.xy, depth, P.view) - eye, forward);
    return seen / max(dot(ray, forward), 1e-3);
}

void main() {
    float shown = clamp(vColor.a, 0.0, 1.0);
    if (shown <= 0.0) discard;
    Effect e;
    e.place = vPlace;
    e.world = vWorld;
    e.centre = vBall.xyz;
    e.radius = vBall.w;
    e.eye = view_begins(vWorld);
    e.ray = normalize(vWorld - e.eye);
    e.limit = solid_after(e.eye, e.ray);
    e.age = vAge.x;
    e.seconds = vAge.y;
    e.seed = vAge.z;
    e.color = vColor.rgb;
    e.light = (vLight0 + vLight1 + vLight2 + vLight3 + vLight4 + vLight5) * LIGHT_ALL_ROUND;
    e.pixel = length(fwidth(vWorld));
    vec4 c = effect(e) * shown;         // light it sends out and share of the scene it hides
    float cover = clamp(c.a, 0.0, 1.0);
    if (cover < 0.002 && max(c.r, max(c.g, c.b)) < 0.002) discard;
    outColor = vec4(c.rgb * vAir.a + vAir.rgb * cover, cover);
}
