// Shared internals of the Vulkan backend. One translation unit per job, see
// src/README.md.
#ifndef DAI_RHI_VULKAN_HPP
#define DAI_RHI_VULKAN_HPP

#include "cull/occlusion.hpp"
#include "dai_range_store.hpp"
#include "rhi_vulkan_caster_trace.hpp"
#include "rhi_vulkan_depth.hpp"
#include "rhi_vulkan_frames.hpp"
#include "rhi_vulkan_morphs.hpp"
#include "rhi_vulkan_texture_upload.hpp"
#include "rhi_vulkan_upload.hpp"
#include "gputex/ahead.hpp"
#include "gputex/texture_data.hpp"
#include "dai_air.h"
#include "dai_ground.h"
#include "dai_render.h"
#include "dai_sky.h"
#include "dai_storm.h"
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <set>
#include <vector>

// FNV-1a, for the caches that ask whether anything has changed.
const uint64_t kHashSeed = 1469598103934665603ULL;
inline uint64_t vk_hash(const void *data, size_t size, uint64_t hash = kHashSeed) {
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) { hash ^= bytes[i]; hash *= 1099511628211ULL; }
    return hash;
}

// ---------------------------------------------------------------- math

struct Mat4 { float m[16]; };   // column major, same as GLSL

void v_norm(float a[3]);
float v_dot(const float a[3], const float b[3]);
void v_cross(const float a[3], const float b[3], float o[3]);
Mat4 mat_identity();
Mat4 mat_mul(const Mat4 &a, const Mat4 &b);
Mat4 mat_look_at(const float eye[3], const float ctr[3], const float up[3]);
// Vulkan clip space: y down, depth 0..1. Both folded in here.
Mat4 mat_perspective(float fov_deg, float aspect, float zn, float zf);
Mat4 mat_ortho(float l, float r, float b, float t, float zn, float zf);
bool mat_invert(const Mat4 &in, Mat4 *out);

// The six planes of a view projection, for sphere and box culling.
struct Frustum {
    static constexpr int NEAR_PLANE = 4, FAR_PLANE = 5;
    float planes[6][4];
    explicit Frustum(const Mat4 &viewproj);
    bool holds_sphere(const dai_vec3 &at, float radius) const;
    // For a light's box: open towards the light, because depth clamping lets a
    // caster in front of the near plane still write the map.
    bool holds_caster(const dai_vec3 &at, float radius) const;
    // Whether the shadow of something there can fall in here. `sun`: where the light comes from.
    bool shaded_by(const dai_vec3 &at, float radius, const float sun[3]) const;
};

// ---------------------------------------------------------------- gpu data

// Must match the uniform block in the shaders, std140. Every member is a
// vec4/mat4 so the layout needs no padding gymnastics.
#define DAI_SHADOW_CASCADES 3
// uniform slots: view 0, view 1, the water's mirrored camera
#define DAI_UBO_SLOTS 3
#define DAI_MAX_SPOT_SHADOWS 4      // spot and area lamps
#define DAI_MAX_POINT_SHADOWS 3     // point lamps, each with a map for every side of a cube
#define DAI_CUBE_SIDES 6
#define DAI_LAMP_MAPS (DAI_MAX_SPOT_SHADOWS + DAI_MAX_POINT_SHADOWS * DAI_CUBE_SIDES)
// every depth only pass of a frame: the sun's cascades, the lamps, and the one that
// finds what is open to the rain
#define DAI_RAIN_VIEW (DAI_SHADOW_CASCADES + DAI_LAMP_MAPS)
#define DAI_SHADOW_VIEWS (DAI_RAIN_VIEW + 1)
#define DAI_UBO_REFLECTION 2

struct FrameUBO {
    Mat4  viewproj;
    Mat4  invviewproj;
    Mat4  lightviewproj[DAI_SHADOW_CASCADES];
    float cascade_split[4];      // view depth where each cascade ends
    float sun_dir[4];       // xyz, w = intensity
    float sun_color[4];     // rgb, w = shadow texel size
    float sky_color[4];     // rgb, w = ambient intensity
    float ground_color[4];  // rgb, w = fog density
    float fog_color[4];     // rgb, w = unused
    float cam_pos[4];       // xyz, w = shadows enabled
    float cam_right[4];     // billboard basis; w = height at which the view begins
    float cam_up[4];
    float quality[4];       // x = shadow filter radius, y = water march steps, z = unused,
                            // w = which of the noise patterns this picture uses
    Mat4  lamp_viewproj[DAI_LAMP_MAPS];
    float lamp_texel[DAI_LAMP_MAPS][4];     // x = shadow texel size at one metre
    float probe_origin[4];  // corner of the probe volume; w = 1 when there is one
    float probe_scale[4];   // metres to texture coordinates; w = spacing
    float reflections[4];   // x = reflection probes, y = their roughest level, z = 1 while one is taken
    float sky_picture[4];   // x = brightness (0 = painted sky), y = turn in rounds, z = the sun is brighter, 0 = none
    float ground_fog[4];    // x = density at y = 0, y = 1 / metres in which it falls to a third
    Mat4  rain_viewproj;    // straight down
    float weather[4];       // x = wetness, y = rain, z = seconds, w = exposure
    Mat4  reproject;        // clip space of this frame -> clip space of the last one
    float rays[4];          // x = strength of traced reflections, y = 1 when there is a sky,
                            // z = metres a pixel is wide at one metre, w = rays per pixel and picture
    float haze[4];          // the rest is described in shaders/include/frame.glsl
    float haze_sunward[4];
    float haze_from[4];
    float mist[4];
    float mist_drift[4];
    float sky_sunward[DAI_SKY_STOPS][4];
    float sky_away[DAI_SKY_STOPS][4];
    float sky_glow[4];
    float sky_stars[4];
    float cloud_low[4];
    float cloud_high[4];
    float cloud_shape[4];
    float kept_sky[4];      // rhi_vulkan_kept_sky.cpp
    float kept_moved[4];
    Mat4  smoke_viewproj;   // the smoke as the sun sees it (rhi_vulkan_smoke_shadow.cpp)
    float rain_wind[4];     // the storm: rhi_vulkan_storm.cpp
    float lightning[4];
    float lightning_bolt[4];
    float wet_spot[DAI_WET_SPOTS][4];
    float wet_much[DAI_WET_SPOTS / 4][4];
    Mat4  seen_now, seen_before;    // of this frame and the last, for motion blur (rhi_vulkan_motion.cpp)
    Mat4  seen_earlier;
    float shutter[4];
};

#define DAI_MAX_MATERIALS 512
#define DAI_MAX_UI_TEXTURES 256
#define DAI_PARTICLE_SETS (2 * FRAMES_IN_FLIGHT)     // mirrored and not

struct TextureEntry {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t width = 0, height = 0, mips = 1;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkDeviceSize bytes = 0;
    float average[4] = { 1, 1, 1, 1 };      // linear, of the whole picture
    // Another one with every new content. Whoever writes into the image has to
    // count it up, or reflections go on showing the old picture.
    uint32_t version = 0;
    // The UI draws by TEXTURE, not by material - a font atlas is a texture that
    // no material ever refers to. Without a set of its own it cannot be bound,
    // and the pass falls back to something else entirely.
    VkDescriptorSet ui_set = VK_NULL_HANDLE;
};

// Push constant block, must match the shaders. 96 bytes: still inside the
// 128 byte guarantee, so no uniform buffer traffic per material switch.
/* The bindings of set 1, see shaders/mesh.frag. */
enum MaterialMap { MAP_BASE_COLOR, MAP_ORM, MAP_NORMAL, MAP_EMISSIVE, MAP_DETAIL, MATERIAL_MAPS };

const float MAX_ANISOTROPY = 8.0f;     // past 8 taps the picture hardly changes

struct MaterialPush {
    float base_color[4];   // rgb + alpha cutoff
    float emissive[4];     // rgb + flags as float
    float scalars[4];      // metallic, roughness, normal strength, transparency
    float extra[4];        // occlusion, has_maps, has_normal_map, shadow view
    float uv[4];           // tiling x, tiling y, offset x, offset y
    float tri[4];          // triplanar: on, 1/metres per repeat, blend, share of emissive at the rim (glass) or translucency
    float detail[4];       // repeats per repeat, strength (0 = no map), anti-tiling, foliage
    float nature[4];       // glass: thickness, refractive index, cracks, drops; the rest: charred, embers, slime, dai_nature + moisture / 2
};

static_assert(sizeof(MaterialPush) <= 128, "more than every Vulkan device takes");

struct MaterialEntry {
    MaterialPush p{};
    dai_texture tex[MATERIAL_MAPS] = {};      // in the order of the bindings
    VkDescriptorSet set = VK_NULL_HANDLE;
    char name[48] = {0};
    float shape = 0;    // width / height of the surface its UV square covers, 0 = unknown
};

#define DAI_MAX_LIGHTS 256
#define DAI_UI_VERTEX_SIZE 20     // vec2 position, vec2 uv, rgba8
// 64 KB of matrices: a crowd of typical rigs
#define DAI_MAX_JOINTS 1024

// std430 layout, matching Light in shaders/include/lamps.glsl
struct GpuLight {
    float position[3]; float range;
    float color[3];    float intensity;
    float direction[3]; float cone_scale;   // normalised; 1 / (cosine of the full cone - cos_outer)
    float cos_outer;   float type;          // an area lamp has its rectangle in place of the cone, see vk_area_lamp_pack()
    float shadow_map;  // 1 + layer in the spot shadow array, 0 = no shadow, NO_MAP = only rays know it
    float baked;       // 1 = its diffuse light is in the light map
};
static_assert(sizeof(GpuLight) == 64, "every lit pixel reads all of them: larger ones slow down every game");

struct MeshEntry {
    uint32_t first_index = 0;
    uint32_t index_count = 0;
    int32_t  vertex_offset = 0;
    uint32_t vertex_count = 0;
    // Geometry lives in one big buffer filled by a bump allocator, so freeing
    // a mesh cannot hand memory back - but it CAN hand the range back, and a
    // reload of the same model asks for the same sizes. Capacity is what the
    // range can hold, index_count what it currently holds.
    uint32_t index_cap = 0;
    uint32_t vertex_cap = 0;
    uint32_t first_morph = 0, morph_cap = 0;    // its range in MorphStore, kept likewise
    uint32_t shapes = 0;        // how many a face can be pushed into
    bool     alive = true;
    uint32_t version = 0;       // another one with every new content, also of other meshes
    // Largest |x|, |y|, |z| over the vertices: culling and LOD selection must
    // not assume a mesh fits the unit cube the built in shapes happen to fit.
    float    extent[3] = { 1, 1, 1 };
    // Its surface is that of this box: it may hide what is behind it (src/cull/).
    bool     solid_box = false;
    dai_vec3 box_lo{}, box_hi{};
    // Coarser levels of this mesh (their own slots), finest first.
    uint32_t lod_count = 0;
    uint32_t lod_mesh[DAI_MAX_LOD_LEVELS - 1] = {};
    float    lod_screen[DAI_MAX_LOD_LEVELS - 1] = {};

    // A part that is gone at a coarse level (the twigs of a far tree) keeps a
    // triangle without size there: a file has no empty meshes. Nothing to draw.
    bool nothing_to_draw() const { return extent[0] == 0 && extent[1] == 0 && extent[2] == 0; }
};

// What the finished frame is stored in; the HDR format is picked per device.
#define DAI_DISPLAY_FORMAT VK_FORMAT_R8G8B8A8_UNORM

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

// The finished scene in linear light, and the glow to mix in; `bloom` may be null.
struct LitPicture {
    VkImageView scene = VK_NULL_HANDLE;
    VkImageView bloom = VK_NULL_HANDLE;
    bool gathered = false;      // the scene is a sum, see shaders/gather.frag
};

// The next frame's place among those that make one picture, see dai_render_gather().
struct Gather {
    uint32_t index = 0, count = 1;
    bool last() const { return index + 1 >= count; }
};

// Where a view is drawn from.
struct Viewpoint {
    float eye[3];
    Mat4 view, proj;
};

// For motion blur: what the host says about the next frame, and where the last ones looked from.
struct Motion {
    struct Look {
        float ago;                              // seconds
        Mat4 seen;                              // world to clip space
    };
    std::vector<dai_render_instance> earlier;   // its things as they stood then, empty = nothing is known
    float seconds = 0.0f, share = -1.0f;        // see dai_render_motion()
    std::vector<Look> path;                     // of the shot, the oldest first, as far back as a streak of rain
    Mat4 seen;
    float eye[3] = {};
    bool known = false;
};

struct dai_terrain;   // src/rhi_vulkan_terrain.cpp
struct dai_scatters;  // src/rhi_vulkan_scatter.cpp
struct dai_water;     // src/rhi_vulkan_water.cpp
struct dai_sea;       // src/rhi_vulkan_sea.cpp
struct dai_reflection;  // src/rhi_vulkan_reflection.cpp
struct dai_scene_effects;   // src/rhi_vulkan_effects.cpp

const uint32_t SIDE_SHADOW_SETS = 4;    // views on displays whose shadows are kept
const uint32_t SIDE_SHARE = 2;          // those pictures are small: their maps have a half of the size

// One array image: a view per layer to render into, one over all of them to
// sample. The rest is the cache that skips layers nothing has changed in.
struct ShadowMaps {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView array = VK_NULL_HANDLE;
    VkImageView layer[DAI_LAMP_MAPS] = {};
    uint32_t size = 0, layers = 0;
    bool filled[DAI_LAMP_MAPS] = {};
    Mat4 last_viewproj[DAI_LAMP_MAPS] = {};
    uint32_t frame = 0;             // counts, so that maps which may wait do not all come in one frame
    CasterTrace drawn[DAI_LAMP_MAPS];
};
static_assert(DAI_LAMP_MAPS >= DAI_SHADOW_CASCADES, "ShadowMaps holds either kind");

// What the scene pass of this frame has to do, as a set of bits. Pipelines that
// draw into it exist once per set in use: code for an effect that is off costs
// time on an integrated GPU even when a branch skips it: the registers it needs
// are taken from every pixel, and fewer of them are lit at once. Bit n switches
// the specialization constant n of the shaders. The later ones come from what is
// drawn, not from the pass.
enum ScenePassBits : uint32_t {
    SCENE_SPOT_SHADOWS = 1 << 0,    // lamps cast shadows
    SCENE_RAYS         = 1 << 1,    // surfaces mirror what rays find (shaders/include/rays.glsl)
    SCENE_BAKED_LIGHT  = 1 << 2,    // light map and probes (shaders/include/baked_light.glsl)
    SCENE_REFLECTION_PROBES = 1 << 3,   // shaders/include/reflection_probes.glsl
    SCENE_WET          = 1 << 4,    // shaders/include/wet.glsl
    SCENE_HAZE         = 1 << 5,    // shaders/include/fog.glsl
    SCENE_GLASS        = 1 << 6,    // light passes through
    SCENE_MAPS         = 1 << 7,    // the material has any (shaders/include/surface_maps.glsl)
    SCENE_TRIPLANAR    = 1 << 8,
    SCENE_ANTI_TILING  = 1 << 9,
    SCENE_AREA_LAMPS   = 1 << 10,   // shaders/include/area_lamps.glsl
    SCENE_PAINTED_SKY  = 1 << 11,   // shaders/include/painted_sky.glsl
    SCENE_AIR          = 1 << 12,   // haze of landscapes and banks of mist (shaders/include/fog.glsl)
    SCENE_FINE_WATER   = 1 << 13,   // waves over the mirrored pass (shaders/include/water_mirror.glsl)
    SCENE_DETAILED_GROUND = 1 << 14,    // broken rock and all maps of the layers (shaders/terrain.frag)
    SCENE_PATTERN      = 1 << 15,   // drawn in a share of the samples: levels of detail that change, foliage
                                    // far away (shaders/include/fade.glsl)
    SCENE_ONLY_HOLES   = 1 << 16,   // the depth of what is cut out, nothing is lit (shaders/mesh.frag)
    SCENE_OVER_PICTURE = 1 << 17,   // after the scene, whose depth is a picture then (shaders/particle.frag)
    SCENE_SMOKE_SHADOW = 1 << 18,   // shaders/include/smoke_shadow.glsl
    SCENE_CHARRED      = 1 << 19,   // shaders/include/charred.glsl
    SCENE_LIVE_PROBES  = 1 << 20,   // the probe grid filled every frame (shaders/include/live_probes.glsl)
    SCENE_SEA          = 1 << 21,   // the water has waves that move it (shaders/include/sea.glsl)
    SCENE_BENDS        = 1 << 22,   // glass that shows a bent picture of the scene (shaders/include/behind_glass.glsl)
    SCENE_WORN         = 1 << 23,   // cracks or drops on glass (shaders/include/glass_wear.glsl)
    SCENE_SLIME        = 1 << 24,   // shaders/include/slime.glsl
    SCENE_DECALS       = 1 << 25,   // there are any (shaders/include/decals.glsl)
    SCENE_FACE         = 1 << 26,   // the mesh has shapes (shaders/include/figure.glsl)
    SCENE_LIVING       = 1 << 27,   // skin, eyes, hair, cloth (shaders/include/living.glsl)
    SCENE_KEPT_SKY     = 1 << 28,   // the painted sky out of pictures (shaders/include/kept_sky.glsl)
};
// What a storm adds to the weather, as the host gave it (src/rhi_vulkan_storm.cpp).
struct StormLook {
    dai_vec2 wind{}, wind_moved{};
    dai_lightning lightning{};
    dai_wet_spot spots[DAI_WET_SPOTS]{};
    uint32_t spot_count = 0;
};

const uint32_t SCENE_PASS_BIT_COUNT = 29;

// Always compiled in: their shaders switch off by uniforms and empty lists, and a bit that
// came on in play (steam, rain, a first decal or reflection box) rebuilt every material.
const uint32_t SCENE_STABLE = SCENE_SPOT_SHADOWS | SCENE_REFLECTION_PROBES | SCENE_WET | SCENE_HAZE |
                              SCENE_AREA_LAMPS | SCENE_SMOKE_SHADOW | SCENE_DECALS;
struct ScenePipeline;     // rhi_vulkan_pipeline.hpp
struct PipelineJob;       // rhi_vulkan_pipeline.hpp
struct dai_warm;          // rhi_vulkan_warm.cpp
void vk_warm_end(dai_renderer *r);      // waits for the workers
struct ReflectionFilterPipeline { VkPipelineLayout layout = VK_NULL_HANDLE; VkPipeline pipe = VK_NULL_HANDLE; };
struct DisplayState;      // rhi_vulkan_display.cpp
struct dai_baked_images;  // src/rhi_vulkan_baked_light.cpp
struct dai_sky_image;     // src/rhi_vulkan_sky.cpp
struct dai_kept_sky;      // src/rhi_vulkan_kept_sky.cpp
struct dai_probe_pictures;  // src/rhi_vulkan_reflection_probes.cpp
struct ReflectionTake;      // src/rhi_vulkan_reflection_take.cpp
struct dai_area_lamps;      // src/rhi_vulkan_area_lamps.cpp
struct dai_rays;            // src/rhi_vulkan_rays.cpp
struct RayUnits;            // src/rhi_vulkan_ray_units.cpp
struct dai_bounce;          // src/rhi_vulkan_bounce.cpp
struct dai_particle_pass;   // src/rhi_vulkan_particles.cpp
struct dai_smoke_shadow;    // src/rhi_vulkan_smoke_shadow.cpp
struct dai_side_pass;       // src/rhi_vulkan_side_view.cpp
struct dai_glass_pass;      // src/rhi_vulkan_glass.cpp
struct dai_decal_pass;     // src/rhi_vulkan_decals.cpp
struct dai_readbacks;      // src/rhi_vulkan_readback.cpp

// What set 2 shows while no rays are drawn (rhi_vulkan_rays.cpp).
struct NoRays {
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    GpuBuffer nothing;
    Image picture;
};

// Which share of the lines this GPU has the time for (src/rhi_vulkan_resolution.cpp).
struct Resolution {
    uint32_t step = 0, spare = 0, settles = 0;
    std::vector<float> took;        // milliseconds of the last frames
};

struct dai_renderer {
    uint32_t width = 1280, height = 720;    // the scene is drawn with
    VkExtent2D shown{ 1280, 720 };          // of the picture and its overlays
    bool realtime = false;                  // dai_render_realtime
    Resolution resolution;
    VkPipeline pipe_magnify = VK_NULL_HANDLE;
    ScenePipeline *pipe_overlays = nullptr;
    VkSampleCountFlagBits msaa = VK_SAMPLE_COUNT_4_BIT;     // what the host asked for
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_4_BIT;  // what the targets have: one where frames are averaged
    uint32_t shadow_size = 2048;
    bool     shadows = true;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    uint32_t qfam = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    FrameSlot slots[FRAMES_IN_FLIGHT];
    FrameSlot *frame = nullptr;         // the one being prepared, slots[slot]
    uint32_t slot = 0;
    VkCommandBuffer cmd = VK_NULL_HANDLE;   // what is recorded into right now

    // The scene goes into hdr (hdr_ms resolves into it), the output pass tone
    // maps it into color_rt (through color_ms) and draws the overlays there.
    // With msaa == 1 the _ms images stay empty.
    Image hdr, hdr_ms, color_rt, color_ms, depth;
    VkFormat hdr_format = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkFormat sum_format = VK_FORMAT_R16G16B16A16_SFLOAT;    // of a gathered picture

    VkDescriptorSetLayout output_dsl = VK_NULL_HANDLE;
    VkDescriptorPool output_pool = VK_NULL_HANDLE;
    // [0] reads what the output pass shows, [1] what is tone mapped off screen
    VkDescriptorSet output_set[FRAMES_IN_FLIGHT][2] = {};
    VkPipelineLayout output_layout = VK_NULL_HANDLE;
    ScenePipeline *pipe_tonemap = nullptr;
    VkPipeline pipe_tonemap_offscreen[2] = {};
    VkSampler output_sampler = VK_NULL_HANDLE;

    ShadowMaps sun_maps;        // one layer per cascade
    ShadowMaps lamp_maps;       // created with the first lamp that casts
    // Those of views on displays: the cascades lie around a camera, and so do the levels
    // of what a lamp shines on. In shared maps each view would wipe out what the other
    // could have kept.
    ShadowMaps side_sun_maps[SIDE_SHADOW_SETS];
    ShadowMaps side_lamp_maps[SIDE_SHADOW_SETS];
    ShadowMaps *sun = &sun_maps, *lamps = &lamp_maps;   // of the frame being drawn
    ShadowMaps rain_cover;      // one layer, created with the first rain
    VkSampler shadow_sampler = VK_NULL_HANDLE;  // compares
    VkSampler depth_sampler = VK_NULL_HANDLE;   // reads the same maps
    uint32_t cascades = DAI_SHADOW_CASCADES;

    GpuBuffer vbo, ibo;
    dai_readbacks *readbacks = nullptr;         // made by the first picture that is read back
    std::vector<PendingUpload> uploads;
    TextureUploads texture_uploads;
    // What vbo and ibo hold: nothing can read graphics memory.
    dai::RangeStore<dai_vertex> vertices;
    dai::RangeStore<uint32_t> indices;

    uint32_t content_version = 0;       // of the last mesh or texture that was filled
    std::vector<MeshEntry> meshes;
    std::vector<uint32_t>  free_meshes;      // slots whose range can be reused
    std::vector<uint32_t>  free_textures;
    std::vector<uint32_t>  free_materials;
    std::vector<VkDescriptorSet> spare_sets;    // of destroyed textures: the pool cannot free them
    uint32_t refusals = 0;                      // resources asked for and not made, see vk_refuse
    char shortage[128] = {};                    // why the last one was not
    std::unique_ptr<gputex::Ahead> ahead;       // announced pictures, made on worker threads
    void (*loading_step)(void *) = nullptr;     // see dai_render_loading_hook
    void *loading_user = nullptr;
    std::vector<TextureEntry> textures;
    std::vector<MaterialEntry> materials;
    DisplayState *displays = nullptr;   // made by the first display texture

    VkDescriptorSetLayout mat_dsl = VK_NULL_HANDLE;
    VkDescriptorSetLayout rays_dsl = VK_NULL_HANDLE;
    VkDescriptorSetLayout behind_dsl = VK_NULL_HANDLE;
    NoRays no_rays;
    VkDescriptorPool mat_pool = VK_NULL_HANDLE;
    VkSampler tex_sampler = VK_NULL_HANDLE;     // pictures: anisotropic
    VkSampler data_sampler = VK_NULL_HANDLE;    // measured values such as heights: never anisotropic
    bool block_compression = false;     // the GPU reads BC5 and BC7
    bool compress_textures = true;

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool dpool = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    // Meshes whose depth goes first pass through depth, or holes when they are cut
    // out, and then known; mesh does both at once, for the rest and the mirrored view.
    ScenePipeline *pipe_depth = nullptr, *pipe_holes = nullptr, *pipe_known = nullptr, *pipe_mesh = nullptr,
                  *pipe_glass = nullptr, *pipe_sky = nullptr, *pipe_rain = nullptr;
    // Depth from a lamp: whole casters, and those whose fragments decide where they are.
    ScenePipeline *pipe_shadow = nullptr, *pipe_shadow_holes = nullptr;
    uint32_t scene_pass = 0;    // ScenePassBits of the pass being recorded
    double pipeline_ms = 0;             // spent building pipelines on the drawing thread
    std::vector<ScenePipeline *> scene_pipelines;           // all alive ones
    std::vector<PipelineJob> *pipeline_queue = nullptr;     // set while collecting for the loading screen
    dai_warm *warm = nullptr;
    VkPipelineCache pipeline_cache = VK_NULL_HANDLE;
    ReflectionFilterPipeline reflection_filter;
    bool pipeline_missing = false;      // a variant could not be built, this frame lacks something
    dai_baked_images *baked_light = nullptr;
    dai_probe_pictures *reflection_probes = nullptr;
    ReflectionTake *probe_take = nullptr;       // pictures still to be drawn
    dai_sky_image *sky_image = nullptr;
    dai_kept_sky *kept_sky = nullptr;       // made by the first frame with a painted sky
    dai_area_lamps *area_lamps = nullptr;
    dai_rays *rays = nullptr;       // made by the first frame that traces any
    RayUnits *ray_units = nullptr;  // null where the card has none
    dai_bounce *bounce = nullptr;   // made by the first frame with live probes
    bool discrete = false;          // a graphics card of its own, not integrated or software
    float sky_look[3] = { 1, 0, 0 };    // brightness, turn, the sun's limit
    std::vector<dai_particle> particles;
    uint32_t particle_count = 0;
    dai_texture particle_texture = 0;           // the host's atlas
    float particle_atlas[3] = { 1, 1, 0 };      // columns, rows, 1 = there is one
    std::map<std::string, std::vector<uint32_t>> game_shaders;      // SPIR-V by name, found before files and built in
    dai_particle_pass *particle_pass = nullptr;
    dai_smoke_shadow *smoke_shadow = nullptr;
    dai_glass_pass *glass = nullptr;
    dai_decal_pass *decal_pass = nullptr;
    dai_side_pass *side_pass = nullptr;         // made by the first view on a screen
    bool side_view = false;                     // the frame being drawn is one
    uint32_t side_number = 0, side_lines = 0;   // which of them, and its height
    double side_gpu_ms = 0.0;                   // of those since the last frame

    ScenePipeline *pipe_ui = nullptr;
    std::vector<uint8_t> ui_verts;      // DAI_UI_VERTEX_SIZE bytes each

    // World-space line list with depth testing (editor grid, debug geometry):
    // an overlay would shine through every object in the scene.
    ScenePipeline *pipe_lines = nullptr;
    std::vector<float> lines;           // xyz
    uint32_t lines_count = 0;
    float lines_color[4] = { 1, 1, 1, 1 };
    uint32_t ui_vertex_count = 0;
    std::vector<uint32_t> ui_batch_counts, ui_batch_textures;

    std::vector<GpuLight> lights;
    uint32_t light_count = 0;
    std::vector<dai_light> light_list;   // the same lights as the host gave them
    int culling = 1;
    uint32_t last_culled = 0, last_visible = 0;
    int occlusion = 1;
    uint32_t last_hidden = 0;
    daicull::Occlusion hiding;          // kept for its memory
    float    lod_bias = 1.0f;
    int      quality = DAI_QUALITY_MEDIUM;
    dai_terrain *terrain = nullptr;
    dai_scatters *scatters = nullptr;
    dai_water *water = nullptr;
    dai_water_desc water_desc{};
    struct dai_underwater *underwater = nullptr;
    dai_sea *sea = nullptr;
    dai_ground_look ground_look{};
    bool water_on = false;
    dai_reflection *reflection = nullptr;

    dai_effects effects{};              // as the host asked for them
    dai_effects active{};               // this frame's, without AUTO
    Gather gather;
    uint32_t noise = 0;                 // dai_render_noise()
    Motion motion;
    dai_scene_effects *scene_effects = nullptr;

    double timestamp_ms = 0.0;                 // milliseconds per tick
    uint64_t timestamp_mask = 0;
    double last_gpu_ms = -1.0;
    std::vector<GpuPassTime> last_passes;
    std::set<dai_texture> hidden_displays;      // drawn by the newest finished frame, and not a pixel to be seen
    uint32_t last_triangles = 0;
    uint32_t last_shadow_triangles = 0;
    uint32_t last_mirror_triangles = 0;

    std::vector<float> joints;  // mat4 each, all characters
    uint64_t joint_hash = 0;    // of the pose, for what rays meet
    MorphStore morphs;          // the shapes of all meshes
    std::vector<float> faces;   // how far each is in use, face after face
    uint64_t face_hash = 0;

    // state the host sets
    float eye[3] = { 8, 6, 12 }, target[3] = { 0, 1, 0 }, up[3] = { 0, 1, 0 };
    float fov = 55.0f, znear = DAI_CAMERA_NEAR, zfar = DAI_CAMERA_FAR;
    float lens_shift[2] = { 0, 0 };     // right and up, in halves of the picture
    // Orthographic when > 0: the value is half the visible height in world
    // units. This is the whole 2D mode - the renderer draws the same world,
    // it just stops applying perspective.
    float ortho_size = 0.0f;
    float view2_ortho = 0.0f;
    float sun_dir[3] = { 0.35f, 0.8f, 0.45f };
    float sun_color[3] = { 1.0f, 0.96f, 0.9f };
    float sun_intensity = 1.3f;
    float sky_color[3] = { 0.20f, 0.36f, 0.72f };
    float ground_color[3] = { 0.28f, 0.26f, 0.24f };
    float ambient = 0.30f;
    float fog_color[3] = { 0.55f, 0.63f, 0.74f };
    float fog_density = 0.0022f;
    float ground_fog = 0.0f, ground_fog_height = 1.0f;
    dai_air air{};                      // include/dai_air.h, read when air_on
    bool air_on = false;
    dai_painted_sky painted_sky{};
    bool painted_sky_on = false;
    float wetness = 0.0f, rain = 0.0f, rain_seconds = 0.0f;
    StormLook storm;
    float exposure = 0.55f;
    float clear[3] = { 0.07f, 0.08f, 0.10f };
    // The rectangle the WORLD pass draws into (pixels). 0 size = the whole
    // frame. The UI pass always gets the whole frame - panels must be able to
    // overlap the scene, the scene must not spill over the panels.
    float world_clip[4] = { 0, 0, 0, 0 };
    // Second world view (the Game panel docked next to the Scene panel): the
    // main pass then draws the world twice, once per rectangle, each with its
    // own camera. Re-armed by the host every frame, cleared at frame end.
    int   view2_active = 0;
    float view2_clip[4] = { 0, 0, 0, 0 };
    float view2_eye[3] = { 8, 6, 12 }, view2_target[3] = { 0, 1, 0 }, view2_up[3] = { 0, 1, 0 };
    float view2_fov = 60.0f;
    uint32_t ubo_stride = 0;   // FrameUBO aligned to minUniformBufferOffsetAlignment
    float shadow_radius = 30.0f;
    int   sky_enabled = 1;

    bool has_surface_ext = false;   // instance level VK_KHR_surface + xlib
    bool has_swapchain_ext = false;  // device level VK_KHR_swapchain

    // ---- post processing ------------------------------------------------
    // post_rt is the composite's destination and the readback source WHEN the
    // chain is on; with it off the frame never touches any of this and the
    // copy still comes straight out of color_rt, which is what keeps the
    // visual tests bit identical.
    VkImage post_rt = VK_NULL_HANDLE;
    VkDeviceMemory post_rt_mem = VK_NULL_HANDLE;
    VkImageView post_rt_view = VK_NULL_HANDLE;

    // For every pass that filters a picture of the screen. tex_sampler REPEATs:
    // a sample past the edge would bring in light from the opposite side.
    VkSampler post_sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout post_dsl = VK_NULL_HANDLE;
    VkDescriptorPool post_pool = VK_NULL_HANDLE;
    VkDescriptorSet set_color = VK_NULL_HANDLE;     // color_rt, rewritten on resize
    VkPipelineLayout post_layout = VK_NULL_HANDLE;
    VkPipeline pipe_post_comp = VK_NULL_HANDLE;
    dai_postfx postfx{};        // enabled = 0: the chain does nothing at all
    bool post_ready = false;    // images + pipelines all built
    // Did the LAST recorded frame go through the chain? What the window
    // backends blit from depends on it, and it is not the same question as
    // "is the chain enabled right now".
    bool post_used = false;

    char device_name[256] = {0};
    char err[256] = {0};
    bool lost = false;              // the device, for good: rhi_vulkan_lost.cpp
    PFN_vkCmdSetCheckpointNV set_checkpoint = nullptr;      // only with DAI_GPU_TRACE
    bool light_held = false;    // dai_render_hold_light
    // The world of a frame drawn while it is held, before the overlays (rhi_vulkan_kept.cpp).
    Image kept;                                 // own copy, where edge smoothing leaves none
    VkImageView kept_view = VK_NULL_HANDLE;     // what to show again, null = nothing
    bool kept_sharpens = false;
    double last_ms = 0.0;
    uint32_t last_draws = 0;
    bool have_frame = false;
};

bool vk_init_default_material(dai_renderer *r);
// Staging upload of one 2D texture, level offsets within `bytes`. The handle
// lives in the same table as the host's textures.
dai_texture vk_texture_upload(dai_renderer *r, VkFormat fmt, const void *bytes, size_t size,
                              const std::vector<gputex::Level> &levels);

// ---- frame sized targets (src/rhi_vulkan_targets.cpp) ----------------------
bool vk_targets_create(dai_renderer *r);
// Everything of the frame's size anew. On failure the old size is back.
dai_result vk_targets_rebuild(dai_renderer *r, VkExtent2D shown, VkExtent2D scene, VkSampleCountFlagBits samples);
void vk_targets_destroy(dai_renderer *r);
bool vk_init_world_pipelines(dai_renderer *r);

// ---- output pass: tone mapping, lines, UI (src/rhi_vulkan_output.cpp) ------
VkFormat vk_pick_hdr_format(VkPhysicalDevice phys);
bool vk_output_init(dai_renderer *r);
// Linear: the HDR scene, still to be tone mapped. ToneMapped: only to be shown.
// Averaged: likewise, out of many frames, which costs a little sharpness.
enum class SourceState { Linear, ToneMapped, Averaged };
// `lit` must be in SHADER_READ_ONLY.
void vk_output_record(dai_renderer *r, const LitPicture &lit, SourceState state);
// Tone maps `source` into a frame sized, single sampled display image, for
// passes that need the picture before lines and UI are on it.
// Pixel by pixel; `area` is the corner of the frame that holds the picture.
void vk_tonemap_offscreen(dai_renderer *r, const LitPicture &lit, const Image &target, VkExtent2D area);
// The batches of dai_render_ui() into the open pass: `area` pixels of it are `units` of theirs.
void vk_ui_draw(dai_renderer *r, ScenePipeline *pipe, VkExtent2D area, VkExtent2D units);
// `alone`: for a pass without depth and without multisampling.
ScenePipeline *vk_create_ui_pipeline(dai_renderer *r, bool alone);
void vk_output_destroy(dai_renderer *r);
// The first view's camera as this frame draws it: one of several frames of a picture
// stands a little beside r->eye. What must not change between them, such as levels of
// detail and shadow maps, goes by r->eye.
Viewpoint vk_viewpoint(const dai_renderer *r, float aspect);
// Without what moves the camera for one frame of many.
Viewpoint vk_resting_viewpoint(const dai_renderer *r);
// rhi_vulkan_occlusion.cpp: takes out of `visible` what is wholly behind walls or hills.
void vk_hide_occluded(dai_renderer *r, const dai_render_instance *inst, std::vector<uint32_t> *visible);
// rhi_vulkan_terrain.cpp: the ground, lowered, as an occluder.
void vk_terrain_occluders(const dai_renderer *r, daicull::Occlusion *into);
Mat4 vk_camera_viewproj(const dai_renderer *r, float aspect);
// The scene value that tone maps to `display`: the clear colour is specified as
// it should appear, but it is written into the HDR target.
void vk_display_to_scene(const dai_renderer *r, const float display[3], float scene[3]);

// ---- shadow maps (src/rhi_vulkan_shadow_maps.cpp) ---------------------------
bool vk_shadow_maps_create(dai_renderer *r, uint32_t size, uint32_t layers, ShadowMaps *out);
void vk_shadow_maps_destroy(dai_renderer *r, ShadowMaps *maps);
// Which maps the sun of this frame has. False: no memory for them.
bool vk_sun_shadow_choose(dai_renderer *r);
// src/rhi_vulkan_weather.cpp
bool vk_weather_init(dai_renderer *r);
void vk_weather_destroy(dai_renderer *r);
void vk_rain_draw(dai_renderer *r);         // into the scene pass, last
void vk_storm_uniforms(const dai_renderer *r, FrameUBO *u);     // src/rhi_vulkan_storm.cpp

// ---- light computed beforehand (src/rhi_vulkan_baked_light.cpp) --------------
// Points the frame's descriptors at images that always exist. false = no memory.
bool vk_baked_light_init(dai_renderer *r);
bool vk_baked_light_active(const dai_renderer *r);
void vk_baked_light_bind(dai_renderer *r);      // binding 7 and the light map, as last given
void vk_baked_light_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_baked_light_group_factors(dai_renderer *r, const float *factors, uint32_t count);
void vk_baked_light_destroy(dai_renderer *r);
void vk_bounce_destroy(dai_renderer *r);

// ---- what smooth surfaces reflect (src/rhi_vulkan_reflection_probes.cpp) -----
bool vk_reflection_probes_init(dai_renderer *r);
bool vk_reflection_probes_active(const dai_renderer *r);
bool vk_reflection_probes_capturing(const dai_renderer *r);     // the frame being drawn is one of their pictures
void vk_reflection_probes_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_reflection_probes_destroy(dai_renderer *r);

// Clear air takes nothing away and shows no shafts of light.
inline bool vk_has_haze(const dai_renderer *r) {
    return r->fog_density > 0.0f || r->ground_fog > 0.0f || (r->air_on && r->air.haze > 0.0f);
}
void vk_air_uniforms(const dai_renderer *r, FrameUBO *u);       // src/rhi_vulkan_air.cpp

// ---- the sky (src/rhi_vulkan_sky.cpp, _painted_sky.cpp) ---------------------
bool vk_sky_init(dai_renderer *r);
bool vk_sky_photographed(const dai_renderer *r);
bool vk_painted_sky_active(const dai_renderer *r);
void vk_painted_sky_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_sky_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_sky_destroy(dai_renderer *r);
// The one picture shaders see as the sky: the photograph or a stand-in, else kept pictures.
void vk_sky_bind(dai_renderer *r, VkSampler sampler, VkImageView view);
bool vk_kept_sky_active(const dai_renderer *r);
void vk_kept_sky_ensure(dai_renderer *r);                  // its pipeline and pictures, ahead of a first frame
bool vk_kept_sky_prepare(dai_renderer *r);      // before the uniforms: what this frame paints and shows
void vk_kept_sky_uniforms(const dai_renderer *r, FrameUBO *u);
void vk_kept_sky_record(dai_renderer *r);
void vk_kept_sky_unbound(dai_renderer *r);      // shaders see another picture now
void vk_kept_sky_again(dai_renderer *r);        // the next frame paints all of it, for a still picture
void vk_kept_sky_destroy(dai_renderer *r);

// ---- lamps with a surface (src/rhi_vulkan_area_lamps.cpp) -------------------
// The table their highlights are looked up in.
// The sides of the lamp's rectangle around the normalised `direction`, both normalised.
void vk_area_lamp_axes(const dai_light &l, const float direction[3], float right[3], float up[3]);
// Its rectangle into the fields a spot has for its cone; `g` holds the rest of the lamp.
void vk_area_lamp_pack(const dai_light &l, GpuLight *g);
bool vk_area_lamps_init(dai_renderer *r);
bool vk_area_lamps_active(const dai_renderer *r);
void vk_area_lamps_destroy(dai_renderer *r);

// ---- GPU time (src/rhi_vulkan_timing.cpp) ----------------------------------
void vk_timing_init(dai_renderer *r, uint32_t valid_bits, float ns_per_tick);
void vk_timing_create(dai_renderer *r, GpuTimer *timer);    // no pool where the queue cannot measure
void vk_timing_begin(dai_renderer *r);
void vk_timing_mark(dai_renderer *r, const char *pass);   // everything since the last mark was `pass`
void vk_timing_collect(dai_renderer *r, const GpuTimer &timer);     // after the fence
void vk_timing_destroy(dai_renderer *r, GpuTimer *timer);

// ---- a graphics card that gave up (src/rhi_vulkan_lost.cpp) ----------------
const char *vk_trace_extension(const std::vector<VkExtensionProperties> &offered);     // null: not asked for or not there
void vk_trace_init(dai_renderer *r);
void vk_trace_mark(const dai_renderer *r, VkCommandBuffer cmd, const char *pass);   // a literal: only the pointer is kept
bool vk_accepted(dai_renderer *r, VkResult result);        // otherwise says why in r->err

// ---- displays behind walls (src/rhi_vulkan_sight.cpp) ----------------------
void vk_sight_create(dai_renderer *r, SightQueries *s);
void vk_sight_begin(dai_renderer *r);       // outside of any pass
bool vk_sight_ask(dai_renderer *r, const MaterialEntry &material);  // true: vk_sight_asked() after the draw
void vk_sight_asked(dai_renderer *r);
void vk_sight_collect(dai_renderer *r, const SightQueries &s);      // after the fence
void vk_sight_destroy(dai_renderer *r, SightQueries *s);

// ---- bounds (src/rhi_vulkan_lod.cpp) --------------------------------------
void  vk_mesh_bounds(MeshEntry *e, const dai_vertex *verts, uint32_t count);
void  vk_mesh_solid(MeshEntry *e, const dai_vertex *verts, const uint32_t *indices);
// World space radius of the sphere around the instance's origin that holds it.
float vk_instance_radius(const dai_renderer *r, const dai_render_instance &in);

const VkMemoryPropertyFlags HOST_MEMORY = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

uint32_t vk_find_mem(VkPhysicalDevice p, uint32_t bits, VkMemoryPropertyFlags want);
bool vk_make_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage,
                    VkMemoryPropertyFlags props, GpuBuffer *out, bool map);
// Mapped memory that is also `preferred`, plain host memory where there is none. Not
// for graphics memory: vk_upload() is the way there.
bool vk_make_mapped_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage,
                           VkMemoryPropertyFlags preferred, GpuBuffer *out);
// Out of a buffer the GPU has finished writing; make it HOST_CACHED, or this crawls.
void vk_read_buffer(const GpuBuffer &from, void *to, size_t bytes);
void vk_free_buffer(dai_renderer *r, GpuBuffer *b);
void vk_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect,
                VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
                uint32_t layers = 1);

/* A descriptor set bound to one texture, for draws that name a texture instead
 * of a material - the UI. Built on first use and cached on the entry. */
VkDescriptorSet vk_texture_set(dai_renderer *r, uint32_t tex);
// A set of the material layout out of mat_pool, a spare one first.
bool vk_take_set(dai_renderer *r, VkDescriptorSet *set);
// Something could not be made: what comes back is a stand-in, so the caller has to say it.
void vk_refuse(dai_renderer *r, const char *why);
void vk_material_forget_texture(dai_renderer *r, dai_texture tex);   // back to the default
// After a material's maps or numbers changed by hand: its descriptor set again.
bool vk_material_rebind(dai_renderer *r, MaterialEntry &m);

// ---- textures (src/rhi_vulkan_texture.cpp) --------------------------------

// Sampled, filled on the GPU later; 0 on failure.
dai_texture vk_texture_create_empty(dai_renderer *r, VkFormat fmt, uint32_t width, uint32_t height, uint32_t mips);
void vk_mip_barrier(VkCommandBuffer cb, VkImage image, uint32_t mip, uint32_t count,
                    VkImageLayout from, VkImageLayout to,
                    VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                    VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

// ---- displays (src/rhi_vulkan_display.cpp) --------------------------------

void vk_display_prepare(dai_renderer *r);   // before the draw list is built
bool vk_is_display(dai_renderer *r, dai_texture tex);
void vk_display_record(dai_renderer *r);    // the new pictures, first in the frame
void vk_display_forget_texture(dai_renderer *r, dai_texture tex);
void vk_display_forget_material(dai_renderer *r, dai_material mat);
void vk_display_destroy(dai_renderer *r);
// A picture the GPU draws itself, between begin and end, as light a display holds: the
// share of `white_light` that comes out as the wanted colour times `white`.
struct DisplayTarget {
    VkImageView view = VK_NULL_HANDLE;      // attached
    uint32_t width = 0, height = 0;
    float white = 0, white_light = 0;
};
bool vk_display_draw_begin(dai_renderer *r, dai_texture tex, DisplayTarget *out);
void vk_display_draw_end(dai_renderer *r, dai_texture tex);

// ---- post processing (src/rhi_vulkan_post.cpp) ----------------------------

// Shared with rhi_vulkan.cpp, which owns image creation and the shader loader.
bool make_image(dai_renderer *r, uint32_t w, uint32_t h, VkFormat fmt, VkSampleCountFlagBits samples,
                VkImageUsageFlags usage, VkImageAspectFlags aspect,
                VkImage *img, VkDeviceMemory *mem, VkImageView *view);
VkShaderModule load_module(dai_renderer *r, const char *name, bool *ok);

// Builds the sampler, the layouts and the pipeline. Called once from
// dai_render_create. Returns false only if the SPIR-V is missing.
bool vk_post_init(dai_renderer *r);
// Creates post_rt at the current size and points the descriptor set at color_rt. Called from create and again from every resize -
// a chain left pointing at a freed image is the resize bug this exists to
// prevent.
bool vk_post_make_targets(dai_renderer *r);
// Frees only the size dependent half, so a resize can rebuild it.
void vk_post_free_targets(dai_renderer *r);
void vk_post_destroy(dai_renderer *r);
// Records the composite into an OPEN command buffer,
// between the UI pass and the readback copy. Returns the image the readback
// should be taken from: post_rt when it ran, color_rt when it did not.
VkImage vk_post_record(dai_renderer *r);

// The image the FINISHED frame lives in: post_rt when the chain ran for the
// last frame, color_rt otherwise. The window backends blit from this rather
// than naming color_rt, or a window would show the unprocessed frame while
// dai_render_readback returned the processed one - the same frame looking
// like two different pictures depending on how you asked for it.
VkImage vk_present_image(dai_renderer *r);

#endif
