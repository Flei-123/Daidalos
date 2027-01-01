// The frame around a game's particle shader (docs/EFFECTS.md, "Shaders of your own"):
// what it is told about the pixel. The game's file follows and defines
// `vec4 effect(Effect e)`, effect_main.glsl comes last.

#include "frame.glsl"
#include "screen_effect.glsl"
#include "particle.glsl"
#include "particle_pixel.glsl"
#include "gradient_noise.glsl"
#include "fog.glsl"

struct Effect {
    vec2  place;        // -1..1 across the sprite
    vec3  world;        // this pixel of the sprite
    vec3  centre;       // the middle of the particle
    float radius;       // metres, half the size of the particle
    vec3  eye;          // where the view ray starts
    vec3  ray;          // unit vector from there through this pixel
    float limit;        // metres along the ray to the first solid surface
    float age;          // 0..1 of the particle's life
    float seconds;      // since it began
    float seed;         // 0..1, its own
    vec3  color;        // of the emitter, at this age
    vec3  light;        // what sun, lamps and sky put on it
    float pixel;        // metres one pixel covers there
};
