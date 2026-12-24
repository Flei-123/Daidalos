// Host facing setters: camera, lights, fog and the per frame batches (UI,
// lines, particles). Nothing here records GPU commands.

#include "rhi_vulkan.hpp"

extern "C" {

void dai_render_camera(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                       float fov_deg, float znear, float zfar) {
    if (!r) return;
    r->eye[0]=eye.x; r->eye[1]=eye.y; r->eye[2]=eye.z;
    r->target[0]=target.x; r->target[1]=target.y; r->target[2]=target.z;
    r->up[0]=up.x; r->up[1]=up.y; r->up[2]=up.z;
    r->fov = fov_deg; r->znear = znear; r->zfar = zfar;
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
    if (!r || !r->joints.mapped) return;
    if (!matrices || !count) { r->joint_count = 0; return; }
    if (count > r->joint_capacity) count = r->joint_capacity;   // clamp, never overrun
    std::memcpy(r->joints.mapped, matrices, (size_t)count * 64);
    r->joint_count = count;
    r->joint_hash = vk_hash(matrices, (size_t)count * 64);
}

uint32_t dai_render_max_joints(dai_renderer *r) { return r ? r->joint_capacity : 0; }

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

void dai_render_lights(dai_renderer *r, const dai_light *lights, uint32_t count) {
    if (!r || !r->lights.mapped) return;
    if (!lights || !count) { r->light_count = 0; return; }
    if (count > r->light_capacity) count = r->light_capacity;
    GpuLight *dst = (GpuLight *)r->lights.mapped;
    for (uint32_t i = 0; i < count; ++i) {
        const dai_light &l = lights[i];
        GpuLight &g = dst[i];
        g.position[0] = l.position.x; g.position[1] = l.position.y; g.position[2] = l.position.z;
        g.range = l.range > 0.01f ? l.range : 1.0f;
        g.color[0] = l.color.x; g.color[1] = l.color.y; g.color[2] = l.color.z;
        g.intensity = l.intensity;
        float dx = l.direction.x, dy = l.direction.y, dz = l.direction.z;
        float len = sqrtf(dx*dx + dy*dy + dz*dz);
        if (len < 1e-6f) { dx = 0; dy = -1; dz = 0; len = 1.0f; }
        g.direction[0] = dx/len; g.direction[1] = dy/len; g.direction[2] = dz/len;
        g.cos_inner = cosf(l.inner_deg * 3.14159265f / 180.0f);
        g.cos_outer = cosf(l.outer_deg * 3.14159265f / 180.0f);
        g.type = (float)l.type;
        g.shadow_map = 0.0f;
        g.baked = l.baked ? 1.0f : 0.0f;
    }
    r->light_count = count;
    r->light_list.assign(lights, lights + count);
}

uint32_t dai_render_max_lights(dai_renderer *r) { return r ? r->light_capacity : 0; }
void dai_render_culling(dai_renderer *r, int on) { if (r) r->culling = on ? 1 : 0; }
uint32_t dai_render_last_culled(dai_renderer *r) { return r ? r->last_culled : 0; }
uint32_t dai_render_last_visible(dai_renderer *r) { return r ? r->last_visible : 0; }

void dai_render_ui(dai_renderer *r, const void *vertices, uint32_t vertex_count,
                   const uint32_t *counts, const uint32_t *textures, uint32_t batches) {
    if (!r) return;
    r->ui_batch_counts.clear();
    r->ui_batch_textures.clear();
    r->ui_vertex_count = 0;
    if (!vertices || !vertex_count || !batches) return;

    const uint32_t stride = 20;                 // vec2 pos + vec2 uv + rgba8
    if (vertex_count > r->ui_capacity) {
        uint32_t cap = r->ui_capacity ? r->ui_capacity : 4096;
        while (cap < vertex_count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * stride, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) return;
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->ui_verts);
        r->ui_verts = nb;
        r->ui_capacity = cap;
    }
    std::memcpy(r->ui_verts.mapped, vertices, (size_t)vertex_count * stride);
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
    if (count > r->lines_capacity) {
        uint32_t cap = r->lines_capacity ? r->lines_capacity : 512;
        while (cap < count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * 12, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) { r->lines_count = 0; return; }
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->lines);
        r->lines = nb;
        r->lines_capacity = cap;
    }
    std::memcpy(r->lines.mapped, xyz, (size_t)count * 12);
    r->lines_count = count;
    r->lines_color[0] = red * alpha; r->lines_color[1] = green * alpha;
    r->lines_color[2] = blue * alpha; r->lines_color[3] = 1.0f;
}

void dai_render_particles(dai_renderer *r, const dai_particle *particles, uint32_t count) {
    if (!r) return;
    if (!particles || !count) { r->particle_count = 0; return; }
    if (count > r->particle_capacity) {
        uint32_t cap = r->particle_capacity ? r->particle_capacity : 1024;
        while (cap < count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * sizeof(dai_particle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) { r->particle_count = 0; return; }
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->particles);
        r->particles = nb;
        r->particle_capacity = cap;
    }
    std::memcpy(r->particles.mapped, particles, (size_t)count * sizeof(dai_particle));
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

void dai_render_ortho(dai_renderer *r, float half_height) {
    if (r) r->ortho_size = half_height > 0.0f ? half_height : 0.0f;
}

void dai_render_ortho2(dai_renderer *r, float half_height) {
    if (r) r->view2_ortho = half_height > 0.0f ? half_height : 0.0f;
}

void dai_render_camera2(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                        float fov_deg) {
    if (!r) return;
    r->view2_eye[0]=eye.x; r->view2_eye[1]=eye.y; r->view2_eye[2]=eye.z;
    r->view2_target[0]=target.x; r->view2_target[1]=target.y; r->view2_target[2]=target.z;
    r->view2_up[0]=up.x; r->view2_up[1]=up.y; r->view2_up[2]=up.z;
    r->view2_fov = fov_deg;
}

void dai_render_world_clip2(dai_renderer *r, float x, float y, float w, float h) {
    if (!r) return;
    if (w <= 0.0f || h <= 0.0f) { r->view2_active = 0; return; }
    if (x < 0.0f) { w += x; x = 0.0f; }
    if (y < 0.0f) { h += y; y = 0.0f; }
    if (x + w > (float)r->width)  w = (float)r->width - x;
    if (y + h > (float)r->height) h = (float)r->height - y;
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
    if (x + w > (float)r->width)  w = (float)r->width - x;
    if (y + h > (float)r->height) h = (float)r->height - y;
    r->world_clip[0] = x; r->world_clip[1] = y;
    r->world_clip[2] = w; r->world_clip[3] = h;
}

} // extern "C"
