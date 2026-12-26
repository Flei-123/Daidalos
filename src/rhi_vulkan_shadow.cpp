// Cascaded sun shadows: whose maps they are, and fitting the cascades to the camera.

#include "rhi_vulkan_frame.hpp"

#include <algorithm>

namespace {

const uint32_t BIND_SUN_MAPS = 1;           // set 0, see shaders/include/lighting.glsl
const uint32_t SIDE_SHARE = 2;              // a picture on a screen is small: its maps have a half of the size

void fit_splits(const dai_renderer *r, float *splits) {
    // The far cascade has to reach where the user looks, not twice a default
    // radius: at R*2 = 60 m, "a little way away" already has no shadows at all.
    // The camera's far plane is the honest answer, clamped so a game with zfar
    // 10 km does not smear one texel over a football field. shadow_radius stays
    // the quality knob for the NEAR cascades.
    float near_d = 0.5f, far_d = r->shadow_radius * 2.0f;
    float want = r->zfar * 0.5f;
    if (want > far_d) far_d = want < 400.0f ? want : 400.0f;
    splits[0] = near_d;
    for (uint32_t i = 1; i <= r->cascades; ++i) {
        float t = (float)i / (float)r->cascades;
        float log_split = near_d * powf(far_d / near_d, t);
        float lin_split = near_d + (far_d - near_d) * t;
        splits[i] = 0.72f * log_split + 0.28f * lin_split;   // practical split scheme
    }
}

// Light space box around the bounding sphere of one slice of the view. The
// sphere (rather than the frustum corners) keeps the box size constant as the
// camera turns, so the shadow edges do not shimmer.
Mat4 fit_cascade(const dai_renderer *r, const float *fwd, float aspect, float n, float f) {
    float t = tanf(r->fov * 3.14159265f / 360.0f);
    float rn = n * t * sqrtf(1.0f + aspect * aspect);
    float rf = f * t * sqrtf(1.0f + aspect * aspect);
    float radius = sqrtf(fmaxf(rn * rn + n * n, rf * rf + f * f));
    // centre the sphere so it covers both slice caps
    float mid = (n + f) * 0.5f;
    float centre_d = mid + (rf * rf - rn * rn) / (4.0f * fmaxf(mid - n, 1e-3f));
    if (centre_d < n) centre_d = mid;
    radius = fmaxf(radius, 1.0f);

    float ctr[3], lp[3], lup[3] = { 0, 1, 0 };
    if (fabsf(r->sun_dir[1]) > 0.98f) { lup[1] = 0; lup[2] = 1; }
    for (int i = 0; i < 3; ++i) {
        ctr[i] = r->eye[i] + fwd[i] * centre_d;
        lp[i] = ctr[i] + r->sun_dir[i] * radius * 2.5f;
    }
    Mat4 view = mat_look_at(lp, ctr, lup);
    // snap the light space origin to whole texels: without this the shadow
    // edges crawl every time the camera moves a fraction of a texel
    float texels = (float)r->sun->size / (2.0f * radius);
    view.m[12] = floorf(view.m[12] * texels) / texels;
    view.m[13] = floorf(view.m[13] * texels) / texels;
    return mat_mul(mat_ortho(-radius, radius, -radius, radius, 0.05f, radius * 6.0f), view);
}

} // namespace

bool vk_sun_shadow_choose(dai_renderer *r) {
    r->sun = r->side_view ? &r->side_sun_maps[r->side_number % SIDE_SUN_SETS] : &r->sun_maps;
    if (!r->sun->image && !vk_shadow_maps_create(r, std::max(r->sun_maps.size / SIDE_SHARE, 1u), r->cascades, r->sun)) {
        vk_shadow_maps_destroy(r, r->sun);
        return false;
    }
    // into the set of this frame alone: the GPU may still read the other one
    VkDescriptorImageInfo info{ r->shadow_sampler, r->sun->array, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = r->frame->dset; w.dstBinding = BIND_SUN_MAPS; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &info;
    vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
    return true;
}

void vk_shadow_fit(const dai_renderer *r, float aspect, ShadowSetup *out) {
    fit_splits(r, out->splits);
    float fwd[3] = { r->target[0] - r->eye[0], r->target[1] - r->eye[1], r->target[2] - r->eye[2] };
    float l = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (l > 1e-6f) { fwd[0] /= l; fwd[1] /= l; fwd[2] /= l; }
    for (uint32_t c = 0; c < r->cascades; ++c)
        out->viewproj[c] = fit_cascade(r, fwd, aspect, out->splits[c], out->splits[c + 1]);
}
