// The uniforms of a frame: what every scene shader knows about camera, light and
// weather (shaders/include/frame.glsl), once per view.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_bounce.hpp"
#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_motion.hpp"
#include "rhi_vulkan_rays.hpp"
#include "rhi_vulkan_water.hpp"

#include <cstdlib>

namespace {

float aspect_of(const dai_renderer *r, const float *clip) {
    // The aspect belongs to the rectangle the world is drawn into, not to the
    // frame - a scene window that is 800x600 on a 3440x1440 desktop is not a
    // 21:9 camera.
    float w = clip[2] > 0.0f ? clip[2] : (float)r->width;
    float h = clip[3] > 0.0f ? clip[3] : (float)r->height;
    return w / h;
}

const float AT_THE_EYE = -1e9f;

// `begins` is the height at which the view begins: that of the water when the eye is
// the mirrored one below it.
void set_camera_fields(FrameUBO *u, const Mat4 &view, const Mat4 &viewproj, const float *eye,
                       float begins = AT_THE_EYE) {
    u->viewproj = viewproj;
    if (!mat_invert(viewproj, &u->invviewproj)) u->invviewproj = mat_identity();
    for (int i = 0; i < 3; ++i) u->cam_pos[i] = eye[i];
    // billboard basis: the view matrix rows are the camera axes in world space
    u->cam_right[0] = view.m[0]; u->cam_right[1] = view.m[4]; u->cam_right[2] = view.m[8];
    u->cam_right[3] = begins;
    u->cam_up[0] = view.m[1];    u->cam_up[1] = view.m[5];    u->cam_up[2] = view.m[9];
}

FrameUBO scene_uniforms(const dai_renderer *r, const ShadowSetup &shadow, uint32_t casters) {
    FrameUBO u{};
    for (uint32_t c = 0; c < DAI_SHADOW_CASCADES; ++c) {
        u.lightviewproj[c] = shadow.viewproj[c < r->cascades ? c : r->cascades - 1];
        u.cascade_split[c] = shadow.splits[c + 1 <= r->cascades ? c + 1 : r->cascades];
    }
    for (uint32_t i = 0; i < shadow.lamps; ++i) {
        u.lamp_viewproj[i] = shadow.viewproj[DAI_SHADOW_CASCADES + i];
        u.lamp_texel[i][0] = 2.0f * shadow.lamp_eye[i].tan_half / shadow.lamp_eye[i].lines;
    }
    u.cascade_split[3] = (float)r->light_count;      // w carries the light count
    for (int i = 0; i < 3; ++i) {
        u.sun_dir[i] = r->sun_dir[i];
        u.sun_color[i] = r->sun_color[i];
        u.sky_color[i] = r->sky_color[i];
        u.ground_color[i] = r->ground_color[i];
        u.fog_color[i] = r->fog_color[i];
    }
    u.sun_dir[3] = r->sun_intensity;
    u.sun_color[3] = 1.0f / (float)r->sun->size;
    u.sky_color[3] = r->ambient;
    u.ground_color[3] = r->fog_density;
    u.ground_fog[0] = r->ground_fog;
    u.ground_fog[1] = 1.0f / r->ground_fog_height;
    if (shadow.rain) u.rain_viewproj = shadow.viewproj[DAI_RAIN_VIEW];
    if (shadow.smoke) u.smoke_viewproj = shadow.smoke_viewproj;
    // SCENE_WET is always compiled in, so wetness without a rain cover to read must be zeroed here
    u.weather[0] = shadow.rain ? r->wetness : 0.0f;
    u.weather[1] = r->rain;
    u.weather[2] = r->rain_seconds;
    u.weather[3] = r->exposure;
    u.cam_pos[3] = (r->shadows && (casters || r->terrain)) ? 1.0f : 0.0f;
    u.quality[0] = r->quality == DAI_QUALITY_LOW ? 1.0f : 2.0f;
    u.quality[1] = r->quality == DAI_QUALITY_LOW ? 0.0f : 16.0f;
    vk_baked_light_uniforms(r, &u);
    vk_bounce_uniforms(r, &u);
    vk_reflection_probes_uniforms(r, &u);
    vk_sky_uniforms(r, &u);
    vk_painted_sky_uniforms(r, &u);
    vk_kept_sky_uniforms(r, &u);
    vk_air_uniforms(r, &u);
    vk_storm_uniforms(r, &u);
    vk_rays_uniforms(r, &u);
    if (u.cam_pos[3] > 0.0f && std::getenv("DAI_DEBUG_SHADOW")) u.cam_pos[3] = 2.0f;
    return u;
}

Mat4 projection(const dai_renderer *r, float aspect) {
    if (r->ortho_size > 0.0f)
        return mat_ortho(-r->ortho_size * aspect, r->ortho_size * aspect,
                         -r->ortho_size, r->ortho_size, r->znear, r->zfar);
    Mat4 proj = mat_perspective(r->fov, aspect, r->znear, r->zfar);
    // a view further right moves the picture left; clip space y points down
    proj.m[8] += r->lens_shift[0];
    proj.m[9] -= r->lens_shift[1];
    return proj;
}

Viewpoint resting_viewpoint(const dai_renderer *r, float aspect) {
    return { { r->eye[0], r->eye[1], r->eye[2] }, mat_look_at(r->eye, r->target, r->up), projection(r, aspect) };
}

} // namespace

float vk_view_aspect(const dai_renderer *r) { return aspect_of(r, r->world_clip); }

Viewpoint vk_resting_viewpoint(const dai_renderer *r) { return resting_viewpoint(r, vk_view_aspect(r)); }

Viewpoint vk_viewpoint(const dai_renderer *r, float aspect) {
    Viewpoint v = resting_viewpoint(r, aspect);
    vk_gather_camera(r, &v);
    return v;
}

Mat4 vk_camera_viewproj(const dai_renderer *r, float aspect) {
    const Viewpoint v = vk_viewpoint(r, aspect);
    return mat_mul(v.proj, v.view);
}

// All views share sun, fog and shadow cascades; each has its own camera.
void vk_write_uniforms(dai_renderer *r, const ShadowSetup &shadow, uint32_t casters, const Reflection *mirror) {
    FrameUBO u = scene_uniforms(r, shadow, casters);
    float aspect = aspect_of(r, r->world_clip);
    vk_motion_uniforms(r, &u);
    Viewpoint camera = vk_viewpoint(r, aspect);
    u.reproject = vk_antialias_camera(r, camera.view, &camera.proj);
    u.quality[3] = vk_antialias_noise(r);
    u.shutter[3] = vk_gather_share(r);
    set_camera_fields(&u, camera.view, mat_mul(camera.proj, camera.view), camera.eye);
    std::memcpy(r->frame->ubo.mapped, &u, sizeof(u));
    if (mirror) {
        FrameUBO m = u;
        set_camera_fields(&m, mirror->view, mirror->viewproj, mirror->eye, r->water_desc.level);
        if (!mat_invert(mirror->ray_viewproj, &m.invviewproj)) m.invviewproj = mat_identity();
        // where the mirrored eye was is not known: only what moves by itself is smeared
        m.seen_before = m.seen_earlier = m.seen_now;
        std::memcpy((char *)r->frame->ubo.mapped + DAI_UBO_REFLECTION * r->ubo_stride, &m, sizeof(m));
    }
    if (!r->view2_active) return;

    float aspect2 = aspect_of(r, r->view2_clip);
    Mat4 proj2 = r->view2_ortho > 0.0f
        ? mat_ortho(-r->view2_ortho * aspect2, r->view2_ortho * aspect2,
                    -r->view2_ortho, r->view2_ortho, r->znear, r->zfar)
        : mat_perspective(r->view2_fov, aspect2, r->znear, r->zfar);
    const Mat4 view2 = mat_look_at(r->view2_eye, r->view2_target, r->view2_up);
    set_camera_fields(&u, view2, mat_mul(proj2, view2), r->view2_eye);
    std::memcpy((char *)r->frame->ubo.mapped + r->ubo_stride, &u, sizeof(u));
}
