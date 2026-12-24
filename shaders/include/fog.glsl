// The air: a haze that thickens with distance, and a layer on the ground that
// thins out upwards from y = 0. Needs include/frame.glsl first.

// Optical depth of the ground layer over `metres` from the camera along `dir`.
float ground_fog_depth(vec3 dir, float metres) {
    float density = F.ground_fog.x, per_metre = F.ground_fog.y;
    if (density <= 0.0) return 0.0;
    // below the ground it gets no thicker, or a camera in a valley sees nothing
    float here = exp(-max(F.cam_pos.y, 0.0) * per_metre);
    float climb = clamp(dir.y * metres * per_metre, -max(F.cam_pos.y, 0.0) * per_metre, 60.0);
    float mean = abs(climb) > 1e-3 ? (1.0 - exp(-climb)) / climb : 1.0;
    return density * here * mean * metres;
}

// Share of the light from `metres` away along `dir` that arrives at the camera.
float clear_air(vec3 dir, float metres) {
    float haze = metres * F.ground_color.w;
    return exp(-haze * haze - ground_fog_depth(dir, metres));
}
