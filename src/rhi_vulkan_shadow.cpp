// Cascaded sun shadows: fitting the cascades and recording their depth passes.

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_terrain.hpp"

#include <algorithm>

namespace {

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
    float texels = (float)r->shadow_size / (2.0f * radius);
    view.m[12] = floorf(view.m[12] * texels) / texels;
    view.m[13] = floorf(view.m[13] * texels) / texels;
    return mat_mul(mat_ortho(-radius, radius, -radius, radius, 0.05f, radius * 6.0f), view);
}

// A cascade may only be reused if NOTHING that casts into it moved. Hashing the
// caster instances is ~10 us for a thousand of them and is the difference
// between a fast shadow and a wrong one.
uint64_t hash_casters(const dai_renderer *r, uint32_t casters) {
    uint64_t h = 1469598103934665603ULL;
    const uint8_t *bytes = (const uint8_t *)r->inst.mapped;
    size_t n = (size_t)casters * sizeof(dai_render_instance);
    for (size_t i = 0; i < n; ++i) { h ^= bytes[i]; h *= 1099511628211ULL; }
    return h;
}

void draw_casters(dai_renderer *r, const DrawList &draws, uint32_t cascade) {
    vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipe_shadow);
    uint32_t dyn0 = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->dset, 1, &dyn0);
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1,
                            &r->materials[0].set, 0, nullptr);
    // which cascade this pass writes travels in the push constant slot the
    // shadow vertex stage reads as "extra.w"
    MaterialPush pc = r->materials[0].p;
    pc.extra[3] = (float)cascade;
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { r->vbo.buf, r->inst.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    for (const DrawRange &g : draws.shadow) {
        const MeshEntry &me = r->meshes[g.mesh];
        vkCmdDrawIndexed(r->cmd, me.index_count, g.count, me.first_index, me.vertex_offset, g.first);
    }
}

void record_cascade(dai_renderer *r, const DrawList &draws, uint32_t cascade) {
    uint32_t ss = r->shadows ? r->shadow_size : 1;
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = r->shadow_layer[cascade]; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = { 1.0f, 0 };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { ss, ss } };
    ri.layerCount = 1; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(r->cmd, &ri);
    if (r->shadows) {
        vk_set_full_viewport(r->cmd, ss, ss);
        if (draws.casters) draw_casters(r, draws, cascade);
        vk_terrain_draw(r, TerrainView::Shadow, (int)cascade, 0);
    }
    vkCmdEndRendering(r->cmd);
}

} // namespace

void vk_shadow_fit(const dai_renderer *r, float aspect, ShadowSetup *out) {
    fit_splits(r, out->splits);
    float fwd[3] = { r->target[0] - r->eye[0], r->target[1] - r->eye[1], r->target[2] - r->eye[2] };
    float l = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (l > 1e-6f) { fwd[0] /= l; fwd[1] /= l; fwd[2] /= l; }
    for (uint32_t c = 0; c < r->cascades; ++c)
        out->lightvp[c] = fit_cascade(r, fwd, aspect, out->splits[c], out->splits[c + 1]);
}

uint32_t vk_shadow_record(dai_renderer *r, const DrawList &draws, const ShadowSetup &setup) {
    // DEPTH_READ_ONLY -> DEPTH_ATTACHMENT (not UNDEFINED): the layers we skip
    // this frame must keep their contents. The pass always runs, so the image
    // ends up in the layout the descriptor set expects even with nothing drawn.
    vk_barrier(r->cmd, r->shadow_img, VK_IMAGE_ASPECT_DEPTH_BIT,
               r->shadow_valid ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               r->cascades);
    // Cascade caching: the distant cascades cover tens of metres and their
    // light matrix is texel snapped, so it only changes when the camera has
    // actually moved far enough. In a fixed camera shot this is ALL of the
    // shadow cost.
    uint64_t hash = hash_casters(r, draws.casters) ^ vk_terrain_signature(r);
    bool casters_same = r->shadow_valid && draws.casters == r->last_casters && hash == r->last_caster_hash;
    uint32_t drawn = 0;
    for (uint32_t c = 0; c < r->cascades; ++c) {
        bool same = casters_same;
        for (int i = 0; i < 16 && same; ++i)
            same = fabsf(setup.lightvp[c].m[i] - r->last_lightvp[c].m[i]) <= 1e-6f;
        r->last_lightvp[c] = setup.lightvp[c];
        if (same) continue;
        ++drawn;
        record_cascade(r, draws, c);
    }
    r->last_casters = draws.casters;
    r->last_caster_hash = hash;
    r->shadow_valid = true;
    vk_barrier(r->cmd, r->shadow_img, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               r->cascades);
    return drawn;
}
