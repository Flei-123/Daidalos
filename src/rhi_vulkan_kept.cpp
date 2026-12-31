#include "rhi_vulkan_kept.hpp"

#include <cstdio>

namespace {

bool make_copy(dai_renderer *r) {
    if (r->kept.view) return true;
    return make_image(r, r->width, r->height, DAI_DISPLAY_FORMAT, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      &r->kept.image, &r->kept.mem, &r->kept.view);
}

} // namespace

void vk_kept_choose(dai_renderer *r, const LitPicture &lit, const Image *smoothed, SourceState state) {
    r->kept_view = VK_NULL_HANDLE;
    // a second view and editor lines are drawn with the world, not over it
    if (!r->light_held || r->view2_active || r->lines_count) return;
    r->kept_sharpens = state == SourceState::Averaged;
    if (smoothed) {
        r->kept_view = smoothed->view;      // nobody writes it before the next whole frame
        return;
    }
    if (!make_copy(r)) return;
    vk_tonemap_offscreen(r, lit, r->kept, { r->width, r->height });
    r->kept_view = r->kept.view;
}

extern "C" dai_result dai_render_kept_frame(dai_renderer *r) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!r->kept_view || !r->have_frame) return DAI_ERR_STATE;
    vk_frame_next(r);
    if (!vk_frame_upload(r, &r->frame->ui_verts, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, r->ui_verts.data(),
                         (size_t)r->ui_vertex_count * DAI_UI_VERTEX_SIZE)) {
        std::snprintf(r->err, sizeof(r->err), "no memory for the overlays");
        return DAI_ERR_OUT_OF_MEMORY;
    }
    vk_frame_begin(r);
    vk_output_record(r, LitPicture{ r->kept_view }, r->kept_sharpens ? SourceState::Averaged : SourceState::ToneMapped);
    vk_timing_mark(r, "output");
    vk_finish_record(r);
    return vk_frame_submit(r) ? DAI_OK : DAI_ERR_STATE;
}
