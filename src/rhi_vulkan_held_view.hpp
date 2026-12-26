// What the host has set for its own picture, kept while the renderer takes another
// one: a reflection probe, the view of a camera on a screen.
#ifndef DAI_RHI_VULKAN_HELD_VIEW_HPP
#define DAI_RHI_VULKAN_HELD_VIEW_HPP

#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cstddef>

class HeldView {
public:
    explicit HeldView(dai_renderer *r) : r_(r) {
        each([](auto &kept, auto &now) { kept = now; });
        std::copy_n(r->eye, CAMERA_FLOATS, camera_);
        std::copy_n(r->clear, 3, clear_);
        std::copy_n(r->world_clip, 4, clip_);
        std::copy_n(r->lens_shift, 2, lens_shift_);
        std::fill_n(r->lens_shift, 2, 0.0f);
        std::fill_n(r->world_clip, 4, 0.0f);
        r->view2_active = 0;
        r->ortho_size = 0;
        r->lines_count = 0;
        r->postfx = dai_postfx{};
    }
    ~HeldView() {
        each([](auto &kept, auto &now) { now = kept; });
        std::copy_n(camera_, CAMERA_FLOATS, r_->eye);
        std::copy_n(clear_, 3, r_->clear);
        std::copy_n(clip_, 4, r_->world_clip);
        std::copy_n(lens_shift_, 2, r_->lens_shift);
    }
    HeldView(const HeldView &) = delete;
    HeldView &operator=(const HeldView &) = delete;

    const dai_effects &effects() const { return effects_; }

private:
    static const size_t CAMERA_FLOATS = 9;      // eye, target and up lie one after the other
    static_assert(offsetof(dai_renderer, target) == offsetof(dai_renderer, eye) + 3 * sizeof(float) &&
                  offsetof(dai_renderer, up) == offsetof(dai_renderer, eye) + 6 * sizeof(float), "copied as one");

    template <class F> void each(F keep) {
        keep(effects_, r_->effects); keep(postfx_, r_->postfx);
        keep(particles_, r_->particle_count); keep(lines_, r_->lines_count); keep(ui_, r_->ui_vertex_count);
        keep(rain_, r_->rain); keep(fog_, r_->fog_density); keep(ground_fog_, r_->ground_fog);
        keep(view2_, r_->view2_active); keep(ortho_, r_->ortho_size);
        keep(fov_, r_->fov); keep(znear_, r_->znear); keep(zfar_, r_->zfar);
        keep(terrain_, r_->terrain); keep(scatters_, r_->scatters);
        keep(water_, r_->water_on); keep(air_, r_->air_on); keep(sky_, r_->sky_enabled);
    }

    dai_renderer *r_;
    dai_effects effects_{};
    dai_postfx postfx_{};
    uint32_t particles_ = 0, lines_ = 0, ui_ = 0;
    float rain_ = 0, fog_ = 0, ground_fog_ = 0;
    int view2_ = 0;
    float ortho_ = 0, fov_ = 0, znear_ = 0, zfar_ = 0;
    dai_terrain *terrain_ = nullptr;
    dai_scatters *scatters_ = nullptr;
    bool water_ = false, air_ = false;
    int sky_ = 0;
    float camera_[CAMERA_FLOATS], clear_[3], clip_[4], lens_shift_[2];
};

#endif
