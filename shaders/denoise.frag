#version 450
// Takes the grain of the few rays per pixel out of a gathered picture: each pixel
// is averaged with those around it whose surroundings look the same as its own,
// as far as that can be told apart from their noise (F. Rousselle, C. Knaus and
// M. Zwicker, "Adaptive Rendering with Non-Local Means Filtering"). Where all
// frames agreed there is no noise, and edges and print stay as they are.

layout(set = 1, binding = 0) uniform sampler2D uColor;      // stored as gather.frag sums it
layout(set = 1, binding = 1) uniform sampler2D uGuide;      // denoise_guide.frag

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = pixels between neighbours, y = how many of them to each side
} P;

layout(location = 0) out vec4 outColor;

const int PATCH = 5;
const ivec2 AROUND[PATCH] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
const float TOLERANCE = 2.0;        // larger: more is taken for noise
const float FLOOR = 1e-5;           // differences this small cannot be seen (0.003 in the square root)
const float CLEAN = 2.5e-6;         // variance below which there is nothing to take out

ivec2 first, last;

vec4 guide(ivec2 at) { return texelFetch(uGuide, clamp(at, first, last), 0); }

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    first = ivec2(P.view.xy);
    last = ivec2(P.view.xy + P.view.zw) - 1;
    vec4 own[PATCH];
    float noisiest = 0.0;
    for (int i = 0; i < PATCH; ++i) {
        own[i] = guide(at + AROUND[i]);
        noisiest = max(noisiest, own[i].a);
    }
    vec4 sum = texelFetch(uColor, at, 0);
    if (noisiest < CLEAN) { outColor = sum; return; }

    int step_ = int(P.settings.x), reach = int(P.settings.y);
    float weights = 1.0;
    for (int y = -reach; y <= reach; ++y)
        for (int x = -reach; x <= reach; ++x) {
            if (x == 0 && y == 0) continue;
            ivec2 there = at + ivec2(x, y) * step_;
            if (any(lessThan(there, first)) || any(greaterThan(there, last))) continue;
            float distance_ = 0.0;
            for (int i = 0; i < PATCH; ++i) {
                vec4 other = guide(there + AROUND[i]);
                vec3 apart = own[i].rgb - other.rgb;
                float mine = own[i].a, theirs = other.a;
                distance_ += (dot(apart, apart) / 3.0 - (mine + min(mine, theirs))) /
                             (FLOOR + TOLERANCE * (mine + theirs));
            }
            float weight = exp(-max(distance_ / float(PATCH), 0.0));
            sum += weight * texelFetch(uColor, there, 0);
            weights += weight;
        }
    outColor = sum / weights;
}
