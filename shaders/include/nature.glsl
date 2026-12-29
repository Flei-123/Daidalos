#ifndef NATURE_GLSL
#define NATURE_GLSL     // living.glsl, cut_out.glsl and mesh.vert bring it in
layout(constant_id = 27) const bool LIVING = false;     // set per pipeline, see ScenePassBits
const int SKIN = 1, EYE = 2, HAIR = 3, CLOTH = 4, MOUTH = 5;       // dai_nature
#endif
