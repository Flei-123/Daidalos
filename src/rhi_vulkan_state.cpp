// Host facing setters: camera, lights, fog and the per frame batches (UI,
// lines, particles). Nothing here records GPU commands.

#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cstdio>

namespace {

bool finite(dai_vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// The one gate every view passes: a NaN or infinite camera reaches the shaders
// as rays that never end and keeps the card busy for minutes. The last good
// camera stays in place.
dai_result refuse_view(dai_renderer *r) {
    std::snprintf(r->err, sizeof(r->err),
                  "camera rejected: its values must be finite, 0 < fov < 180 and znear < zfar");
    return DAI_ERR_INVALID_ARG;
}

bool usable_view(dai_vec3 eye, dai_vec3 target, dai_vec3 up, float fov_deg) {
    return finite(eye) && finite(target) && finite(up) && fov_deg > 0.0f && fov_deg < 180.0f;
}

} // namespace

extern "C" {

dai_result dai_render_camera(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                             float fov_deg, float znear, float zfar) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!usable_view(eye, target, up, fov_deg) || !std::isfinite(znear) || !std::isfinite(zfar) || !(znear < zfar))
        return refuse_view(r);
    r->eye[0]=eye.x; r->eye[1]=eye.y; r->eye[2]=eye.z;
    r->target[0]=target.x; r->target[1]=target.y; r->target[2]=target.z;
    r->up[0]=up.x; r->up[1]=up.y; r->up[2]=up.z;
    r->fov = fov_deg; r->znear = znear; r->zfar = zfar;
    return DAI_OK;
}

dai_result dai_render_lens_shift(dai_renderer *r, float right, float up) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!std::isfinite(right) || !std::isfinite(up)) return refuse_view(r);
    r->lens_shift[0] = right; r->lens_shift[1] = up;
    return DAI_OK;
}

void dai_render_light(dai_renderer *r, dai_vec3 d) {
    if (!r) return;
    float v[3] = { d.x, d.y, d.z }; v_norm(v);
    r->sun_dir[0]=v[0]; r->sun_dir[1]=v[1]; r->sun_dir[2]=v[2];
}

void dai_render_sun(dai_renderer *r, dai_vec3 dir, dai_vec3 color, float intensity) {
    if (!r) return;
    dai_render_light(r, dir);
    r->sun_color[0]=color.x; r->sun_color[1]=color.y; r->sun_color[2]=color.z;
    r->sun_intensity = intensity;
}

void dai_render_ambient(dai_renderer *r, dai_vec3 sky, dai_vec3 ground, float intensity) {
    if (!r) return;
    r->sky_color[0]=sky.x; r->sky_color[1]=sky.y; r->sky_color[2]=sky.z;
    r->ground_color[0]=ground.x; r->ground_color[1]=ground.y; r->ground_color[2]=ground.z;
    r->ambient = intensity;
}

void dai_render_clear_color(dai_renderer *r, float rr, float gg, float bb) {
    if (!r) return;
    r->clear[0]=rr; r->clear[1]=gg; r->clear[2]=bb;
}

void dai_render_sky(dai_renderer *r, int enabled) { if (r) r->sky_enabled = enabled; }

void dai_render_joints(dai_renderer *r, const float *matrices, uint32_t count) {
    if (!r || !matrices || !count) return;
    if (count > DAI_MAX_JOINTS) count = DAI_MAX_JOINTS;   // clamp, never overrun
    r->joints.assign(matrices, matrices + (size_t)count * 16);
    r->joint_hash = vk_hash(matrices, (size_t)count * 64);
}

uint32_t dai_render_max_joints(dai_renderer *r) { return r ? DAI_MAX_JOINTS : 0; }

dai_light dai_light_point(dai_vec3 p, dai_vec3 c, float intensity, float range) {
    dai_light l{};
    l.position = p; l.color = c; l.intensity = intensity;
    l.range = range > 0.01f ? range : 1.0f;
    l.direction = { 0, -1, 0 };
    l.inner_deg = 0; l.outer_deg = 180.0f;
    l.type = DAI_LIGHT_POINT;
    return l;
}

dai_light dai_light_spot(dai_vec3 p, dai_vec3 dir, dai_vec3 c, float intensity,
                         float range, float inner, float outer) {
    dai_light l = dai_light_point(p, c, intensity, range);
    l.direction = dir;
    l.inner_deg = inner;
    l.outer_deg = outer > inner ? outer : inner + 1.0f;
    l.type = DAI_LIGHT_SPOT;
    return l;
}

dai_light dai_light_area(dai_vec3 p, dai_vec3 dir, dai_vec3 right, float width, float height,
                         dai_vec3 c, float intensity, float range) {
    dai_light l = dai_light_point(p, c, intensity, range);
    l.direction = dir;
    l.right = right;
    l.width = width; l.height = height;
    l.type = DAI_LIGHT_AREA;
    return l;
}

void dai_render_lights(dai_renderer *r, const dai_light *lights, uint32_t count) {
    if (!r) return;
    if (!lights || !count) { r->light_count = 0; return; }
    if (count > DAI_MAX_LIGHTS) count = DAI_MAX_LIGHTS;
    r->lights.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        const dai_light &l = lights[i];
        GpuLight &g = r->lights[i];
        g.position[0] = l.position.x; g.position[1] = l.position.y; g.position[2] = l.position.z;
        g.range = l.range > 0.01f ? l.range : 1.0f;
        g.color[0] = l.color.x; g.color[1] = l.color.y; g.color[2] = l.color.z;
        g.intensity = l.intensity;
        float dx = l.direction.x, dy = l.direction.y, dz = l.direction.z;
        float len = sqrtf(dx*dx + dy*dy + dz*dz);
        if (len < 1e-6f) { dx = 0; dy = -1; dz = 0; len = 1.0f; }
        g.direction[0] = dx/len; g.direction[1] = dy/len; g.direction[2] = dz/len;
        g.cos_outer = cosf(l.outer_deg * 3.14159265f / 180.0f);
        g.cone_scale = 1.0f / fmaxf(cosf(l.inner_deg * 3.14159265f / 180.0f) - g.cos_outer, 1e-4f);
        g.type = (float)l.type;
        g.shadow_map = 0.0f;
        // negative: not baked, and that much of the lamp's glass shows (lamp_glass.glsl)
        g.baked = l.baked ? 1.0f : l.type == DAI_LIGHT_SPOT ? -l.pattern : 0.0f;
        if (l.type == DAI_LIGHT_AREA) vk_area_lamp_pack(l, &g);
    }
    r->light_count = count;
    r->light_list.assign(lights, lights + count);
}

uint32_t dai_render_max_lights(dai_renderer *r) { return r ? DAI_MAX_LIGHTS : 0; }
void dai_render_culling(dai_renderer *r, int on) { if (r) r->culling = on ? 1 : 0; }
uint32_t dai_render_last_culled(dai_renderer *r) { return r ? r->last_culled : 0; }
void dai_render_occlusion(dai_renderer *r, int on) { if (r) r->occlusion = on ? 1 : 0; }
uint32_t dai_render_last_hidden(dai_renderer *r) { return r ? r->last_hidden : 0; }
uint32_t dai_render_last_visible(dai_renderer *r) { return r ? r->last_visible : 0; }

void dai_render_ui(dai_renderer *r, const void *vertices, uint32_t vertex_count,
                   const uint32_t *counts, const uint32_t *textures, uint32_t batches) {
    if (!r) return;
    r->ui_batch_counts.clear();
    r->ui_batch_textures.clear();
    r->ui_vertex_count = 0;
    if (!vertices || !vertex_count || !batches) return;

    const uint8_t *bytes = static_cast<const uint8_t *>(vertices);
    r->ui_verts.assign(bytes, bytes + (size_t)vertex_count * DAI_UI_VERTEX_SIZE);
    r->ui_vertex_count = vertex_count;
    for (uint32_t i = 0; i < batches; ++i) {
        r->ui_batch_counts.push_back(counts[i]);
        r->ui_batch_textures.push_back(textures[i]);
    }
}

void dai_render_lines(dai_renderer *r, const float *xyz, uint32_t count,
                      float red, float green, float blue, float alpha) {
    if (!r) return;
    if (!xyz || !count) { r->lines_count = 0; return; }
    r->lines.assign(xyz, xyz + (size_t)count * 3);
    r->lines_count = count;
    r->lines_color[0] = red * alpha; r->lines_color[1] = green * alpha;
    r->lines_color[2] = blue * alpha; r->lines_color[3] = 1.0f;
}

void dai_render_particles(dai_renderer *r, const dai_particle *particles, uint32_t count) {
    if (!r) return;
    if (!particles || !count) { r->particle_count = 0; return; }
    r->particles.assign(particles, particles + count);
    r->particle_count = count;
}

void dai_render_fog(dai_renderer *r, float density, dai_vec3 color) {
    if (!r) return;
    r->fog_density = density;
    r->fog_color[0]=color.x; r->fog_color[1]=color.y; r->fog_color[2]=color.z;
}

void dai_render_ground_fog(dai_renderer *r, float density, float height) {
    if (!r) return;
    r->ground_fog = std::max(density, 0.0f);
    r->ground_fog_height = std::max(height, 0.05f);
}

void dai_render_shadow_extent(dai_renderer *r, float radius) { if (r && radius > 0.1f) r->shadow_radius = radius; }
void dai_render_exposure(dai_renderer *r, float e) { if (r && e > 0.0f) r->exposure = e; }

dai_result dai_render_ortho(dai_renderer *r, float half_height) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!std::isfinite(half_height)) return refuse_view(r);
    r->ortho_size = half_height > 0.0f ? half_height : 0.0f;
    return DAI_OK;
}

dai_result dai_render_ortho2(dai_renderer *r, float half_height) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!std::isfinite(half_height)) return refuse_view(r);
    r->view2_ortho = half_height > 0.0f ? half_height : 0.0f;
    return DAI_OK;
}

dai_result dai_render_camera2(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                              float fov_deg) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!usable_view(eye, target, up, fov_deg)) return refuse_view(r);
    r->view2_eye[0]=eye.x; r->view2_eye[1]=eye.y; r->view2_eye[2]=eye.z;
    r->view2_target[0]=target.x; r->view2_target[1]=target.y; r->view2_target[2]=target.z;
    r->view2_up[0]=up.x; r->view2_up[1]=up.y; r->view2_up[2]=up.z;
    r->view2_fov = fov_deg;
    return DAI_OK;
}

void dai_render_world_clip2(dai_renderer *r, float x, float y, float w, float h) {
    if (!r) return;
    if (w <= 0.0f || h <= 0.0f) { r->view2_active = 0; return; }
    if (x < 0.0f) { w += x; x = 0.0f; }
    if (y < 0.0f) { h += y; y = 0.0f; }
    if (x + w > (float)r->shown.width)  w = (float)r->shown.width - x;
    if (y + h > (float)r->shown.height) h = (float)r->shown.height - y;
    r->view2_clip[0] = x; r->view2_clip[1] = y;
    r->view2_clip[2] = w; r->view2_clip[3] = h;
    r->view2_active = 1;
}

void dai_render_world_clip(dai_renderer *r, float x, float y, float w, float h) {
    if (!r) return;
    if (w <= 0.0f || h <= 0.0f) { r->world_clip[2] = r->world_clip[3] = 0.0f; return; }
    // Clamp to the frame: a window half off the right edge clips, not wraps.
    if (x < 0.0f) { w += x; x = 0.0f; }
    if (y < 0.0f) { h += y; y = 0.0f; }
    if (x + w > (float)r->shown.width)  w = (float)r->shown.width - x;
    if (y + h > (float)r->shown.height) h = (float)r->shown.height - y;
    r->world_clip[0] = x; r->world_clip[1] = y;
    r->world_clip[2] = w; r->world_clip[3] = h;
}

} // extern "C"
