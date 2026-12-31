// NaN and infinity by their bits: WGSL, which the browser gets, has no isnan() and lets a
// compiler assume there are none.
#ifndef DAI_BROKEN_NUMBER_GLSL
#define DAI_BROKEN_NUMBER_GLSL

bool broken_number(vec3 v) {
    return any(greaterThanEqual(floatBitsToUint(v) & 0x7fffffffu, uvec3(0x7f800000u)));
}

#endif
