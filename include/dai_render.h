/*
 * Daidalos rendering interface.
 *
 * Backend agnostic and general purpose: meshes, materials, a sun, a sky and
 * shadows. The simulation core never calls into it - the host does, once per
 * frame, with whatever it wants on screen. Swapping Vulkan for D3D12, Metal
 * or a Unity bridge means replacing one .cpp, not touching the engine.
 *
 * The reference backend is Vulkan 1.3 with dynamic rendering (no VkRenderPass,
 * no framebuffer objects). It renders offscreen and can read the frame back,
 * which is how it is regression tested without a display: render a canonical
 * scene, read the pixels, check them against arithmetic. See
 * tests/test_render_visual.cpp.
 *
 * Conventions, pinned by those tests:
 *   right handed world, +Y up
 *   +X is right on screen, +Y is up on screen
 *   front faces are the OUTSIDE of a closed mesh
 *   scale is a half extent for boxes, a radius for spheres
 */
#ifndef DAI_RENDER_H
#define DAI_RENDER_H

#include "daidalos.h"
#include "dai_effects.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_renderer dai_renderer;

/* ---- creation ---------------------------------------------------------- */

typedef struct dai_render_desc {
    uint32_t width;         /* 0 -> 1280 */
    uint32_t height;        /* 0 -> 720  */
    int      msaa;          /* 0/1 -> off, 2, 4, 8. Falls back to the highest supported. */
    int      shadow_size;   /* 0 -> 2048, <0 -> no shadow map */
    int      prefer_device; /* 0 -> first discrete GPU, else the first device found */
    int      validation;    /* 1 -> enable VK_LAYER_KHRONOS_validation if present */
    int      fine_light;    /* 1 -> the light of the scene in 64 instead of 32 bits a pixel: no steps in a
                             * dawn sky or a fog. For films; a game does without */
} dai_render_desc;

DAI_API dai_renderer *dai_render_create(const dai_render_desc *desc, char *err, size_t err_len);
DAI_API void          dai_render_destroy(dai_renderer *r);
DAI_API const char   *dai_render_device_name(dai_renderer *r);
/* 1 = the graphics card's own units find what rays meet, 0 = its shaders do, which
 * shows the same and takes longer. DAI_RAY_UNITS=0 in the environment asks for that. */
DAI_API int           dai_render_ray_units(dai_renderer *r);

/* ---- meshes ------------------------------------------------------------ */

/* A mesh handle. The built in ones exist in every renderer and are always
 * valid; anything above DAI_MESH_BUILTIN_COUNT comes from mesh_create/load. */
typedef uint32_t dai_mesh;

enum {
    DAI_MESH_BOX = 0,      /* unit cube,      scale = half extent            */
    DAI_MESH_SPHERE,       /* unit sphere,    scale = radius                 */
    DAI_MESH_CAPSULE,      /* radius 1,       scale = radius, param = half height of the shaft */
    DAI_MESH_CYLINDER,     /* radius 1, y +-1,scale = (radius, half height, radius) */
    DAI_MESH_CONE,         /* radius 1, y +-1                                */
    DAI_MESH_PLANE,        /* 1x1 quad in XZ, faces +Y, scale = half extent  */
    DAI_MESH_BUILTIN_COUNT
};

typedef struct dai_vertex {
    dai_vec3 position;
    dai_vec3 normal;
    float    cap;          /* capsule shaft offset along Y, 0 for normal meshes;
                            * the renderer's own use where a mesh has shapes  */
    float    u, v;         /* texture coordinates                             */
    uint8_t  joints[4];    /* skinning: which joints influence this vertex    */
    float    weights[4];   /* their weights; all zero = not skinned           */
} dai_vertex;

/* Uploads a mesh. Indices may be NULL for a non indexed triangle list.
 * Returns 0 (DAI_MESH_BOX) on failure - check dai_render_last_error. */
DAI_API dai_mesh dai_render_mesh_create(dai_renderer *r, const dai_vertex *verts, uint32_t vcount,
                                        const uint32_t *indices, uint32_t icount);

/* Loads a Wavefront OBJ (v/vn/f, triangles and quads, normals generated when
 * the file has none). Enough to get real art into the engine. */
DAI_API dai_mesh dai_render_mesh_load_obj(dai_renderer *r, const char *path);

DAI_API uint32_t dai_render_mesh_count(dai_renderer *r);
/* Gives the mesh's slot and its slice of the geometry buffer back. The handle
 * is dead afterwards - drawing it draws nothing - and the slice is handed to
 * the next mesh that fits in it, which is what stops an editor that reloads
 * the same model all afternoon from growing without bound. Builtin meshes are
 * shared and cannot be destroyed. */
DAI_API void     dai_render_mesh_destroy(dai_renderer *r, dai_mesh m);
/* Slots ever handed out vs slots currently alive - they differ once anything
 * has been freed. */
DAI_API uint32_t dai_render_mesh_live(dai_renderer *r);
DAI_API uint32_t dai_render_mesh_tris(dai_renderer *r, dai_mesh m);

/* ---- levels of detail -------------------------------------------------- */

#define DAI_MAX_LOD_LEVELS 4

/* One level of detail as plain CPU data. This is the hand over format between
 * whatever simplifies a mesh and the renderer: a producer fills an array of
 * these, finest first, and never needs the renderer to do it.
 *
 * `screen_size` is the fraction of the view height the instance's bounding
 * sphere covers (its diameter). The level is drawn once that fraction falls
 * BELOW the value, so it is independent of scale, field of view and
 * resolution. Level 0 is the full mesh and its screen_size is ignored; the
 * following ones must be > 0 and strictly decreasing. */
typedef struct dai_mesh_lod_level {
    const dai_vertex *vertices;
    uint32_t          vertex_count;
    const uint32_t   *indices;
    uint32_t          index_count;
    float             screen_size;
} dai_mesh_lod_level;

/* Uploads 1..DAI_MAX_LOD_LEVELS levels and returns ONE handle. Instances name
 * that handle and the renderer picks the level per instance and frame, from
 * the camera of the first view only - nothing about it is remembered between
 * frames, so a replay draws the same levels. dai_render_mesh_destroy on the
 * handle frees every level. Returns 0 (DAI_MESH_BOX) on failure. */
DAI_API dai_mesh dai_render_mesh_create_lods(dai_renderer *r, const dai_mesh_lod_level *levels,
                                             uint32_t count);
/* Scales every screen_size threshold: 1 = as authored, 2 = switch to coarser
 * levels twice as early (cheaper), 0.5 = keep detail longer. */
DAI_API void     dai_render_lod_bias(dai_renderer *r, float bias);
/* Triangles submitted by the last frame, shadow passes excluded. */
DAI_API uint32_t dai_render_last_triangles(dai_renderer *r);
/* Triangles of objects and scattered copies in the shadow maps the last frame drew;
 * a map that still held true counts nothing. */
DAI_API uint32_t dai_render_last_shadow_triangles(dai_renderer *r);
/* And those of the picture the water mirrors, 0 without one. */
DAI_API uint32_t dai_render_last_mirror_triangles(dai_renderer *r);

/* ---- textures and materials -------------------------------------------- */

/* A texture handle. 0 is a 1x1 white texture that always exists, so a material
 * with no maps is still valid. */
typedef uint32_t dai_texture;

/* A material handle. 0 is the default: white, matte, no maps. */
typedef uint32_t dai_material;

/* What a texture is for. It decides the colour space - getting that backwards is
 * the single most common texture bug there is - and whether the picture may be
 * block compressed: the maps of a surface may, at a quarter of the memory; UI,
 * fonts and exact values are kept as they are. */
typedef enum dai_texture_use {
    DAI_TEXTURE_VALUES     = 0,   /* linear, exact: fonts, masks, heights       */
    DAI_TEXTURE_PICTURE    = 1,   /* sRGB, exact: icons, signs in the UI        */
    DAI_TEXTURE_COLOR_MAP  = 2,   /* sRGB surface map: base colour, emissive    */
    DAI_TEXTURE_DATA_MAP   = 3,   /* linear surface map: occlusion/rough/metal  */
    DAI_TEXTURE_NORMAL_MAP = 4,   /* tangent space normals; only x and y are kept */
    DAI_TEXTURE_FOLIAGE_MAP = 5   /* sRGB, alpha = the share of the pixel that is
                                   * covered, for dai_material_desc::foliage   */
} dai_texture_use;

DAI_API dai_texture dai_render_texture_create(dai_renderer *r, const uint8_t *rgba,
                                              uint32_t w, uint32_t h, int use);
DAI_API dai_texture dai_render_texture_load(dai_renderer *r, const char *path, int use);
/* The same picture, already in memory. A shipped game has its PNGs inside its
 * own executable, so there is no path to open - the host reads the bytes out
 * of the archive and hands them over. */
DAI_API dai_texture dai_render_texture_load_memory(dai_renderer *r, const void *bytes,
                                                   size_t len, int use);
/* Long loads. An announced picture is decoded and compressed on worker threads; loading the
 * same bytes for the same use afterwards only uploads it. announce_end forgets what was never
 * loaded. The hook runs on the loading thread, after every upload and while it waits. */
DAI_API void        dai_render_texture_announce(dai_renderer *r, const void *bytes, size_t len, int use);
DAI_API void        dai_render_texture_announce_file(dai_renderer *r, const char *path, int use);
/* The same work, but only into the cache on disk and on the calling thread, which may be any: for
 * what a later load will ask for. Does nothing where the cache has it, or nothing is compressed. */
DAI_API void        dai_render_texture_keep(const dai_renderer *r, const void *bytes, size_t len, int use);
DAI_API void        dai_render_texture_announced(dai_renderer *r, uint32_t *loaded, uint32_t *announced);
DAI_API void        dai_render_texture_announce_end(dai_renderer *r);
DAI_API void        dai_render_loading_hook(dai_renderer *r, void (*step)(void *user), void *user);
/* Calls that hook: for long work on the renderer's thread, between two of its pieces. */
DAI_API void        dai_render_loading_step(dai_renderer *r);
/* Geometry on its way to the card. A frame takes all of it along, a loading picture only a
 * portion. uploads_step() sends one portion with an otherwise empty frame and returns 1 while
 * more waits: call it until 0 before a first frame, so that none has to carry a whole scene. */
DAI_API size_t      dai_render_uploads_pending(const dai_renderer *r);
DAI_API int         dai_render_uploads_step(dai_renderer *r);
/* Waits until the card has drawn everything sent to it. */
DAI_API void        dai_render_wait(dai_renderer *r);
DAI_API uint32_t    dai_render_texture_count(dai_renderer *r);
DAI_API uint32_t    dai_render_texture_live(dai_renderer *r);
/* GPU memory of all textures, mips included. */
DAI_API uint64_t    dai_render_texture_bytes(dai_renderer *r);
/* Milliseconds spent so far building pipelines in the middle of drawing: each is
 * a hitch the first time a game shows something new. */
DAI_API double      dai_render_pipeline_ms(const dai_renderer *r);

/* Builds ahead everything the scene as set up now can ask for, on worker threads: call it
 * once materials, meshes, effects and sky are in place. Until _poll returns 1 only
 * _loading_picture may draw, and no material, mesh or setting may change. */
DAI_API void        dai_render_warm_begin(dai_renderer *r);
DAI_API int         dai_render_warm_poll(dai_renderer *r, uint32_t *done, uint32_t *total);
/* A moving progress picture of share 0..1, to present like any frame. */
DAI_API dai_result  dai_render_loading_picture(dai_renderer *r, float share, float seconds);
/* Surface maps loaded from now on are compressed (the default) or not. Returns
 * whether they are: 0 on a GPU without block compression, whatever was asked. */
DAI_API int         dai_render_texture_compression(dai_renderer *r, int on);
DAI_API int         dai_render_texture_blocks(const dai_renderer *r);       /* ... whether they are, without changing it */
/* Destroys the image and hands the slot back. Any material still sampling it
 * is pointed at the default texture first, so no descriptor is left dangling.
 * Texture 0 is the default and is never destroyed. */
DAI_API void        dai_render_texture_destroy(dai_renderer *r, dai_texture t);

/* One material model, glTF 2.0 metallic-roughness. Four maps, no node graph:
 *
 *   base_color_tex   sRGB   albedo, alpha in A
 *   orm_tex          linear R = ambient occlusion, G = roughness, B = metallic
 *   normal_tex       linear tangent space normal map
 *   emissive_tex     sRGB   glow
 *   detail_tex       linear close-up normal and brightness, see below
 *
 * The first four are exactly what Blender's Principled BSDF exports through
 * glTF, so the round trip needs no shader graph and no baking - see docs/MATERIALS.md.
 * Scalars multiply their map, so a material can be pure numbers, pure
 * textures, or both. */
typedef enum dai_nature {
    DAI_NATURE_PLAIN = 0,
    DAI_NATURE_SKIN,             /* soft, reddish shadow edges, pores            */
    DAI_NATURE_EYE,              /* wet, softly lit                              */
    DAI_NATURE_HAIR,             /* glossy across the strands, which run along v;
                                  * the alpha of its map covers a share          */
    DAI_NATURE_CLOTH,            /* with a nap                                   */
    DAI_NATURE_MOUTH             /* teeth and tongue: light that came past lips  */
} dai_nature;

typedef struct dai_material_desc {
    dai_vec3    base_color;      /* multiplies base_color_tex, default 1,1,1   */
    float       metallic;        /* multiplies orm.b, default 0                */
    float       roughness;       /* multiplies orm.g, default 1                */
    dai_vec3    emissive;        /* multiplies emissive_tex, default 0         */
    float       normal_strength; /* 0 -> 1                                     */
    float       occlusion;       /* how much of orm.r is applied, 0 -> 1       */
    float       alpha_cutoff;    /* >0 enables alpha testing                   */
    float       transparency;    /* 0..1, how much light from behind gets
                                  * through; >0 draws it after everything solid
                                  * and without a shadow. Reflections stay. Below
                                  * 0.85 it gets milky, the rest is swallowed   */
    dai_vec2    uv_scale;        /* tiling per axis, 0 -> 1, below 0 mirrored    */
    dai_vec2    uv_offset;       /* scrolling; the sampler repeats, so any      *
                                  * value works and 1.0 is one full wrap        */
    dai_texture base_color_tex;
    dai_texture orm_tex;
    dai_texture normal_tex;
    dai_texture emissive_tex;
    uint32_t    flags;           /* dai_material_flags                          */
    const char *name;
    /* World projection (DAI_MAT_TRIPLANAR). The maps are projected along the
     * three world axes and blended by the surface normal, so a mesh needs no
     * UV set at all - which is what a wall built out of boxes and CSG has.
     * `triplanar_scale` is the edge length of one repeat IN METRES, not a
     * repeat count: a number that stays true when the wall gets longer.
     * `triplanar_blend` is the sharpness of the blend between the three
     * projections; 1 is a wide wash, 8 is a hard edge, 4 is the default and
     * hides the corner without smearing the faces. Both are ignored unless
     * the flag is set, and uv_scale/uv_offset keep their meaning for every
     * material that is not projected. */
    float       triplanar_scale; /* metres per repeat, 0 -> 1                   */
    float       triplanar_blend; /* blend sharpness, 0 -> 4, clamped to 1..16   */
    /* A second, finer map on top, for a surface seen from close by: R and G
     * lean the normal, B brightens or darkens, 0.5 changes nothing. A .daitex
     * with "detail": true bakes one. It repeats `detail_repeat` times within
     * one repeat of the other maps. */
    dai_texture detail_tex;
    float       detail_repeat;   /* 0 -> 8                                      */
    float       detail_strength; /* 0 = off, default 1                          */
    float       emissive_rim;    /* transparent materials, 0..1: the share of
                                  * emissive that shows only where the surface
                                  * turns away from the eye, as at the bevels of
                                  * edge-lit glass; see dai_glow.h              */
    float       foliage;         /* above 0 the surface stands for more leaves than
                                  * a pixel can show, as a far tree does: alpha is
                                  * the share of the samples it covers instead of
                                  * a cutout, and normals stray around the map's: 0.5 a
                                  * little, from 2 on nearly all ways           */
    float       translucency;    /* 0..1, for thin leaves: the share of the sun's
                                  * scattered light that leaves on the other side.
                                  * Above 0 the surface has next to no gloss, as
                                  * leaves that lie all ways have none. Not for
                                  * glass, see transparency                      */
    float       charred;         /* 0..1, multiplies orm.a: how far the surface is
                                  * burnt. It blackens, splits into blocks and gets
                                  * ash; from 0.6 on its cracks are alight       */
    float       embers;          /* how bright those cracks are, 0 = burnt out  */
    float       thickness;       /* glass: metres of it that light crosses. Above 0
                                  * it bends what is behind it, and base_color is
                                  * what white light has become after 1 cm       */
    float       refraction;      /* glass: refractive index, 0 -> 1.5           */
    float       cracks;          /* glass, 0..1: a few, long ones .. shattered.
                                  * They lie on the body and grow with the value */
    float       drops;           /* glass, 0..1: water on it, some running down
                                  * the body with dai_render_weather's time     */
    float       slime;           /* 0..1, not on glass: a thick wet skin of folds
                                  * and wrinkles. They move where a mesh writes how
                                  * far it has come: v = y - metres moved        */
    int         nature;          /* dai_nature, not on glass: a light model of its
                                  * own, as people need it (docs/PEOPLE.md)      */
    float       moisture;        /* 0..1, on DAI_NATURE_SKIN: sweat, rain        */
} dai_material_desc;

#define DAI_DETAIL_REPEAT 8.0f
#define DAI_REFRACTION_GLASS 1.5f

typedef enum dai_material_flags {
    /* Project the maps in WORLD space instead of sampling a UV set. Costs
     * three samples per map instead of one - see docs/MATERIALS.md. */
    DAI_MAT_TRIPLANAR = 1 << 0,
    DAI_MAT_CHECKER   = 1 << 1,  /* procedural checker, needs no texture at all */
    /* Shifts the maps from patch to patch so a large floor or wall shows no
     * repeat. For irregular surfaces (soil, rock, rust); it breaks bricks and
     * tiles. Costs twice the samples. */
    DAI_MAT_ANTI_TILE = 1 << 2
} dai_material_flags;

DAI_API dai_material_desc dai_material_desc_default(void);
DAI_API dai_material      dai_render_material_create(dai_renderer *r, const dai_material_desc *desc);
DAI_API uint32_t          dai_render_material_count(dai_renderer *r);
/* Without the destroyed ones, whose slots wait for reuse. */
DAI_API uint32_t          dai_render_material_live(dai_renderer *r);
/* Materials, textures and meshes that could not be made since the renderer exists (no slot
 * or memory left); `why` (may be null) receives the latest reason, "" if there was none. */
DAI_API uint32_t          dai_render_refusals(dai_renderer *r, const char **why);
/* Rewrites an existing material in place - same handle, same descriptor set
 * unless the textures changed. This is what animates a material: bump
 * uv_offset every frame for water or lava instead of leaking a new material
 * per frame. Returns DAI_OK, or DAI_ERR_NOT_FOUND for an unknown handle. */
DAI_API dai_result        dai_render_material_update(dai_renderer *r, dai_material mat,
                                                     const dai_material_desc *desc);
/* Hands the slot back for reuse. The descriptor set is kept and rewritten by
 * the next material that lands in this slot. Material 0 is the default. */
DAI_API void              dai_render_material_destroy(dai_renderer *r, dai_material mat);

/* ---- displays ------------------------------------------------------------ */

/* A monitor, a billboard: a texture whose picture changes while it is shown.
 * `white` (0..1) is how bright its white comes out on screen; the picture keeps
 * its colours whatever the exposure. 0 on failure. Destroy it like any texture. */
DAI_API dai_texture dai_render_display_create(dai_renderer *r, uint32_t width, uint32_t height, float white);
/* The next picture: sRGB, 3 bytes per pixel, row by row. It goes up with the
 * next frame, without waiting for the GPU. */
DAI_API dai_result dai_render_display_write(dai_renderer *r, dai_texture display, const uint8_t *rgb);
/* Every material called `material` glows with the display's picture, also ones
 * created afterwards. display 0 gives them their own look back. */
DAI_API void dai_render_material_show(dai_renderer *r, const char *material, dai_texture display);
/* 1 = the newest frame the GPU has finished drew something that shows it, and all
 * of that was behind something else. The answer is a frame or two old. */
DAI_API int dai_render_display_hidden(dai_renderer *r, dai_texture display);
/* What a loader knows about the surface a material covers: width / height of
 * the UV square on it. */
DAI_API void dai_render_material_shape(dai_renderer *r, dai_material mat, float aspect);
/* That of the materials called `material`: 0 unknown, -1 there is none. */
DAI_API float dai_render_material_aspect(dai_renderer *r, const char *material);
/* "" for one without a name, or that does not exist. */
DAI_API const char *dai_render_material_name(dai_renderer *r, dai_material mat);

/* ---- quality ------------------------------------------------------------ */

/* One switch for the costs that matter on integrated graphics:
 *
 *            sun shadows  water reflections           terrain/mesh detail
 *   LOW      3x3 filter   sky only                    switches down earlier
 *   MEDIUM   5x5 filter   sky + terrain silhouette    as authored (default)
 *   HIGH     5x5 filter   planar: the scene mirrored  terrain detail 1.5x as far
 *   ULTRA    as HIGH; only differs in the effects it allows
 *
 * It also decides what dai_render_effects() turns on, see dai_effects.h.
 */
typedef enum dai_quality {
    DAI_QUALITY_LOW = 0,
    DAI_QUALITY_MEDIUM,
    DAI_QUALITY_HIGH,
    DAI_QUALITY_ULTRA
} dai_quality;
DAI_API void dai_render_quality(dai_renderer *r, int quality);
/* Copied, stays until changed. NULL switches all of them off. */
DAI_API void dai_render_effects(dai_renderer *r, const dai_effects *fx);

/* ---- terrain ------------------------------------------------------------ */

#define DAI_TERRAIN_LAYERS 4

typedef struct dai_terrain_layer {
    dai_vec3    color;       /* linear albedo, multiplies the texture          */
    dai_texture texture;     /* 0 -> built in noise detail only                */
    float       tile;        /* metres per texture repeat, 0 -> 4              */
    float       roughness;   /* 0 -> 0.95                                      */
    dai_texture normal;      /* 0 -> none. This and the next at high and ultra */
    float       bumps;       /* strength of the normal map, 0 -> 1             */
    dai_texture orm;         /* occlusion and roughness in red and green, 0 ->
                              * none. Where two layers meet, what lies open
                              * reaches further than what lies deep            */
} dai_terrain_layer;

/* A square heightmap, drawn with distance levels of detail that morph into
 * each other, so there are no cracks and no popping. Sample (0,0) is at
 * `origin`, x grows with the column and z with the row. The quad diagonal
 * matches dai_world_set_terrain's collision shape exactly.
 *
 * `weights` blends the four layers per sample (RGBA = layer 0..3). NULL picks
 * them from the shape: 0 flat ground, 1 steep rock, 2 the shore band just
 * above `shore_height`, 3 patches on flat ground. Broken rock, growth on its ledges
 * and snow: dai_ground.h. */
typedef struct dai_terrain_desc {
    const float      *heights;      /* samples * samples, relative to origin.y */
    uint32_t          samples;      /* 2..4097 per side                        */
    float             spacing;      /* metres between samples                  */
    dai_vec3          origin;
    const uint8_t    *weights;      /* samples * samples * 4, or NULL          */
    dai_terrain_layer layers[DAI_TERRAIN_LAYERS];
    float             shore_height; /* world Y, only for automatic weights     */
    float             rock_from;    /* as well: degrees of slope at which rock */
    float             rock_full;    /* begins and is all; both 0 -> 35 and 51  */
    float             lod_distance; /* metres drawn at full detail, 0 -> auto  */
} dai_terrain_desc;

/* Replaces the terrain (NULL removes it). The data is copied. */
DAI_API dai_result dai_render_terrain(dai_renderer *r, const dai_terrain_desc *desc);
/* New heights for the same terrain, samples * samples of them: layers, weights and
 * noise stay, which makes this cheap enough for a crater during play. */
DAI_API dai_result dai_render_terrain_heights(dai_renderer *r, const float *heights);

/* ---- water -------------------------------------------------------------- */

/* A calm lake: one horizontal surface with ripples, Fresnel reflection, a colour
 * that follows the depth above the terrain and a soft shore. Depth and shore come
 * from dai_render_terrain's heights; without a terrain the water is uniformly deep.
 * At low and medium quality the ripples are two scrolling maps that mirror the sky
 * and the terrain's outline. From high on they are waves without a repeat, and they
 * mirror the scene as drawn: glass, glowing things and lamps in the mist too. */
typedef struct dai_water_desc {
    float       level;           /* world Y of the surface                    */
    float       min_x, min_z;    /* extent                                    */
    float       max_x, max_z;
    dai_vec3    shallow_color;   /* linear albedo at the shore                */
    dai_vec3    deep_color;
    float       deep_at;         /* metres of depth reaching deep_color, 0 -> 4 */
    float       shore_fade;      /* metres of depth over which it fades in, 0 -> 0.6 */
    float       ripple_size;     /* metres per ripple repeat, 0 -> 9          */
    float       ripple_strength; /* 0 -> mirror flat                          */
    dai_vec2    flow;            /* metres per second the ripples drift       */
    float       time;            /* seconds, from the host: never the clock   */
    dai_texture normal_map;      /* tangent space, linear; 0 -> built in      */
    float       gusts;           /* 0..1: wind roughens the lake in patches; high quality and up */
} dai_water_desc;

/* Copied, stays until changed; NULL removes the water. */
DAI_API void dai_render_water(dai_renderer *r, const dai_water_desc *desc);

/* ---- what to draw ------------------------------------------------------ */

typedef struct dai_render_instance {
    dai_vec3 position;
    dai_quat rotation;
    dai_vec3 scale;        /* per axis; box: half extent, sphere: radius     */
    dai_vec3 color;        /* linear albedo, 0..1                            */
    uint32_t mesh;         /* dai_mesh                                       */
    float    param;        /* capsule: half height of the shaft              */
    float    roughness;    /* multiplies the material roughness (default 1)  */
    float    emissive;     /* 0..1, lifts the object out of the lighting      */
    uint32_t flags;        /* dai_render_flags                                */
    uint32_t material;     /* dai_material, 0 = default                       */
    uint32_t joint_offset; /* first joint matrix for this instance            */
    uint32_t joint_count;  /* 0 = not skinned                                 */
    uint32_t face;         /* 1 + its first weight in dai_render_faces(), 0 =
                            * at rest (dai_morph.h)                           */
    /* Per instance UV. Tiling: 0,0 falls back to the material's uv_scale, so
     * a zero initialised instance keeps whatever the material says. Offset is
     * ADDED to the material's, which is what lets a hundred conveyor belts
     * share one material and still scroll out of phase. */
    dai_vec2 uv_scale;
    dai_vec2 uv_offset;
    uint32_t light_map;    /* 1 + its rectangle in the light map, 0 = none
                            * (dai_baked_light.h)                             */
    /* These four bytes are one number for the shaders. */
    uint8_t  cracks, drops; /* on glass, 255 = 1: added to what the material has */
    uint16_t decal_group;   /* decals of the same group stick to it, 0 = only
                             * those of the world (dai_decals.h)               */
} dai_render_instance;

/* Uploads joint matrices for the NEXT frame. Instances index into this array
 * through joint_offset; one buffer holds every skinned character in the frame,
 * so skinning costs one upload rather than one per character. */
DAI_API void dai_render_joints(dai_renderer *r, const float *matrices4x4, uint32_t count);
DAI_API uint32_t dai_render_max_joints(dai_renderer *r);

/* The upper 16 bits are the renderer's own. */
typedef enum dai_render_flags {
    DAI_RI_NO_SHADOW   = 1 << 0,   /* does not cast a shadow                 */
    DAI_RI_CHECKER     = 1 << 1,   /* checkerboard pattern in world XZ       */
    DAI_RI_WIREFRAME   = 1 << 2,   /* reserved                               */
    DAI_RI_UNSEEN      = 1 << 3    /* the camera of the frame does not see it: mirrors, side
                                    * views, rays and shadows do             */
} dai_render_flags;

/* Convenience: fills in the sane defaults (scale 1, identity rotation,
 * roughness 1). Use it instead of zero initialising, a zero scale draws
 * nothing and a zero quaternion is not a rotation. */
DAI_API dai_render_instance dai_render_instance_default(void);

/* One drawable piece of something that is not a single shape - an imported
 * model with five objects in it, say. Mesh and material are its own; the
 * transform is relative to whatever the piece belongs to. */
typedef struct dai_render_part {
    uint32_t mesh;
    uint32_t material;
    dai_vec3 position;
    dai_quat rotation;
    dai_vec3 scale;
} dai_render_part;

/* ---- particles --------------------------------------------------------- */

/* What the renderer needs per particle. Filled by dai_particles_fill (see
 * dai_particles.h) or by hand - the renderer does not care where they come
 * from. Drawn as camera facing billboards over the lit scene, in the given order,
 * depth tested against it but not writing depth. */
typedef struct dai_particle {
    dai_vec3 position;
    float    size;        /* world units, diameter                          */
    dai_vec3 color;       /* linear                                          */
    float    alpha;       /* 0..1; with DAI_BLEND_ADD it is the intensity    */
    float    rotation;    /* radians                                         */
    uint32_t blend;       /* dai_particle_blend: 0 = alpha, 1 = additive     */
    uint32_t frame;       /* atlas cell, row major; ignored without an atlas  */
    /* The rest may stay 0. */
    dai_vec3 axis;        /* metres it is drawn out along; 0 = round          */
    float    softness;    /* metres in front of a surface over which it fades */
    float    age;         /* 0..1 of its life: smoke frays, flames burn out   */
    float    seconds;     /* since it began: flames move with it              */
    float    seed;        /* 0..1, which picture of its kind it wears         */
    dai_vec3 velocity;    /* metres per second, read by motion blur only      */
} dai_particle;

/* Points the particle pass at a texture atlas: `cols` x `rows` cells, indexed
 * row major by dai_particle.frame. Pass texture 0 to go back to the built in
 * soft dot. One atlas per frame - particles are the one place where a texture
 * switch per effect would cost more than it buys. */
DAI_API void dai_render_particle_atlas(dai_renderer *r, dai_texture tex, uint32_t cols, uint32_t rows);

/* A particle shader of the game (docs/EFFECTS.md). `dai_render_effect_source` wraps the
 * game's GLSL, which defines `vec4 effect(Effect e)`, into a whole fragment shader;
 * returns its length, writes it when `size` is large enough. Compiled to SPIR-V,
 * `dai_render_particle_effect` takes it under `name` (again: replaces it) and returns the
 * `blend` of particles it draws, -1 when the card refuses it. */
#define DAI_BLEND_FIRST_EFFECT 5
DAI_API size_t dai_render_effect_source(const char *game_glsl, char *out, size_t size);
DAI_API int dai_render_particle_effect(dai_renderer *r, const char *name, const void *spirv, size_t bytes);

/* Hands the renderer the particles for the NEXT dai_render_frame call. The
 * pointer is copied, not retained. Pass count 0 to clear. */
DAI_API void dai_render_particles(dai_renderer *r, const dai_particle *particles, uint32_t count);

/* Smoke and flames wear pictures that take a second or two to compute, the first time
 * on a computer; then they lie in the texture cache. This starts
 * it in the background, so call it while loading; the first frame with a particle of
 * that DAI_BLEND_* waits for what is left. */
DAI_API void dai_render_particles_expect(dai_renderer *r, int blend);

/* World-space line list for the NEXT frame: `xyz_pairs` is vertex_count
 * positions (x,y,z interleaved), drawn as GL-style lines between consecutive
 * pairs. Depth tested against the scene but not writing depth - editor grids
 * and debug geometry belong here, NOT in the UI overlay, or they shine
 * through every object. Drawn in view 0 only. */
DAI_API void dai_render_lines(dai_renderer *r, const float *xyz_pairs, uint32_t vertex_count,
                              float red, float green, float blue, float alpha);

/* ---- lights ------------------------------------------------------------ */

typedef enum dai_light_type {
    DAI_LIGHT_POINT = 0,
    DAI_LIGHT_SPOT  = 1,
    DAI_LIGHT_AREA  = 2     /* a rectangle, bright on the side `direction` leaves */
} dai_light_type;

/* The lamps, on top of the directional sun. Spots and area lamps cast shadows
 * (dai_effects.h), points do not: that would be six depth passes for one lamp.
 *
 * Far away an area lamp gives what a spot of the same intensity gives in its
 * middle, whatever its size: a larger one is softer, not brighter. */
typedef struct dai_light {
    dai_vec3 position;
    float    range;        /* metres; intensity reaches zero here            */
    dai_vec3 color;
    float    intensity;    /* multiplies colour                              */
    dai_vec3 direction;    /* spot only, points away from the light          */
    float    inner_deg;    /* spot cone, full brightness inside this angle   */
    float    outer_deg;    /* spot cone, zero outside this angle             */
    uint32_t type;         /* dai_light_type                                 */
    uint32_t baked;        /* 1 = its diffuse light is in the light map
                            * already; surfaces without one still get it live */
    dai_vec3 right;        /* area only: the way its width runs               */
    float    width, height;     /* area only: metres                          */
    uint32_t unmirrored;   /* area only: 1 = surfaces do not reflect it       */
    uint32_t shadow;       /* point only: 1 = throws shadows. Others always do;
                            * this one takes six maps, so it has to be asked   */
    float    pattern;      /* spot only: 0..1 how much the lamp's glass shows   */
} dai_light;

DAI_API dai_light dai_light_point(dai_vec3 position, dai_vec3 color, float intensity, float range);
DAI_API dai_light dai_light_spot(dai_vec3 position, dai_vec3 direction, dai_vec3 color,
                                 float intensity, float range, float inner_deg, float outer_deg);
DAI_API dai_light dai_light_area(dai_vec3 position, dai_vec3 direction, dai_vec3 right, float width, float height,
                                 dai_vec3 color, float intensity, float range);

/* Uploads the lights for the NEXT frame. Count 0 clears them. */
DAI_API void     dai_render_lights(dai_renderer *r, const dai_light *lights, uint32_t count);
DAI_API uint32_t dai_render_max_lights(dai_renderer *r);

/* ---- culling ----------------------------------------------------------- */

/* Frustum culling is on by default. Instances whose bounding sphere is outside
 * the camera frustum never reach the GPU. dai_render_last_culled() reports how
 * many were dropped, which is the number that tells you whether your scene
 * layout is doing anything sensible. */
DAI_API void     dai_render_culling(dai_renderer *r, int enabled);
DAI_API uint32_t dai_render_last_culled(dai_renderer *r);
DAI_API uint32_t dai_render_last_visible(dai_renderer *r);
/* Occlusion culling, on by default: instances wholly behind solid, opaque boxes
 * or the terrain are not drawn for the camera (docs/OCCLUSION.md). */
DAI_API void     dai_render_occlusion(dai_renderer *r, int enabled);
DAI_API uint32_t dai_render_last_hidden(dai_renderer *r);

/* ---- UI overlay -------------------------------------------------------- */

/* Hands the renderer the UI batches for the NEXT frame; drawn last, in screen
 * space, with no depth test. Pass count 0 to clear. The vertex layout is
 * dai_ui_vertex from dai_ui.h, but the renderer does not include that header -
 * it takes raw floats, so a host with its own UI can feed this too. */
DAI_API void dai_render_ui(dai_renderer *r, const void *vertices, uint32_t vertex_count,
                           const uint32_t *batch_counts, const uint32_t *batch_textures,
                           uint32_t batch_count);

/* ---- camera, sun, sky --------------------------------------------------
 * The camera calls refuse values that are not finite (and a camera a field of
 * view outside 0..180 or znear >= zfar): they return DAI_ERR_INVALID_ARG, keep what
 * was set before and say why in dai_render_last_error. */

/* The clip planes of a camera nobody set up: from 2 cm to 5 km. Depth is
 * reversed, so this wide range does not make the distance flicker. */
#define DAI_CAMERA_NEAR 0.02f
#define DAI_CAMERA_FAR 5000.0f

DAI_API dai_result dai_render_camera(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                               float fov_deg, float znear, float zfar);
/* Moves the picture as a shift lens does, in halves of its width and height: with
 * up = 0.5 a level camera shows more of what is above it and upright things stay
 * parallel. 0, 0 is an ordinary lens. First view only, not orthographic. */
DAI_API dai_result dai_render_lens_shift(dai_renderer *r, float right, float up);
/* Direction the light travels FROM (i.e. towards the scene from that side). */
DAI_API void dai_render_light(dai_renderer *r, dai_vec3 dir);
DAI_API void dai_render_sun(dai_renderer *r, dai_vec3 dir, dai_vec3 color, float intensity);
DAI_API void dai_render_ambient(dai_renderer *r, dai_vec3 sky_color, dai_vec3 ground_color, float intensity);
DAI_API void dai_render_clear_color(dai_renderer *r, float rr, float gg, float bb);
/* 1 -> procedural sky gradient (default), 0 -> flat clear colour. */
DAI_API void dai_render_sky(dai_renderer *r, int enabled);
/* density 0 disables distance fog. */
DAI_API void dai_render_fog(dai_renderer *r, float density, dai_vec3 color);
/* A layer of the same colour on the ground: `density` per metre at y = 0, a
 * third of it `height` metres above. density 0 (the default) removes it. */
DAI_API void dai_render_ground_fog(dai_renderer *r, float density, float height);
/* Radius of the world the shadow map covers, centred on the camera target. */
DAI_API void dai_render_shadow_extent(dai_renderer *r, float radius);
DAI_API void dai_render_exposure(dai_renderer *r, float exposure);

/* ---- window and presentation ------------------------------------------- */

/* The renderer draws offscreen and stays that way; a window is a consumer of
 * the finished frame, not a different rendering path. That is what keeps the
 * headless tests and the on screen build byte identical - and it means a
 * window backend is ~300 lines instead of a rewrite.
 *
 * X11, Wayland and Win32 today, one file each, same four functions. */
typedef struct dai_window dai_window;

DAI_API dai_window *dai_window_open(dai_renderer *r, const char *title,
                                    uint32_t width, uint32_t height, char *err, size_t err_len);
DAI_API void        dai_window_close(dai_window *w);

/* ---- one frame, several windows ---------------------------------------
 * A window blits the WHOLE offscreen frame by default. Give it a rectangle
 * and it blits only that part of it, which is what lets one rendered frame
 * feed several windows: the host draws the editor into the top of a taller
 * frame and each torn off panel into a strip below it, and every window
 * shows its own strip.
 *
 * No renderer state changes and no second render pass: the blit already had
 * a source rectangle, it was simply always the whole image. Passing 0,0,0,0
 * puts it back to the whole image.
 *
 * The rectangle is in the OFFSCREEN frame's pixels (dai_render_resize), not
 * in the window's. */
DAI_API void dai_window_source_rect(dai_window *w, int x, int y, int width, int height);

/* Where the window sits on the DESKTOP, in screen pixels, and how big it is.
 * A torn off panel has to be movable past the edge of the editor and onto a
 * second monitor - that is the whole point of tearing it off - and that means
 * the position is the operating system's business, not a rectangle clipped
 * inside another window.
 *
 * dai_window_move returns 0 if the backend cannot place its own windows.
 * Wayland is that backend by design: a client there does not get to say where
 * it is, so the compositor decides and the answer is an honest 0 rather than
 * a silent no-op. */
DAI_API int  dai_window_move(dai_window *w, int x, int y);
DAI_API int  dai_window_position(dai_window *w, int *x, int *y);
DAI_API void dai_window_resize(dai_window *w, uint32_t width, uint32_t height);
/* The whole screen it is on, without a frame; off puts it back where it was. */
DAI_API void dai_window_fullscreen(dai_window *w, int on);
/* Borderless and always on top, the way a tool palette floats. */
DAI_API void dai_window_tool_style(dai_window *w, int on);

/* Pumps events. Returns 0 once the window has been closed. */
DAI_API int  dai_window_poll(dai_window *w);
/* Undo a close request. The window is not destroyed when the user presses the
 * X - the backend only records that it was asked to go - so a host that has an
 * unsaved document can ask the question and then decide to stay open.
 * Meaningless (and harmless) at any other time. */
DAI_API void dai_window_keep_open(dai_window *w);
/* Blits the last rendered frame to the screen. */
DAI_API dai_result dai_window_present(dai_window *w);

/* Key codes. These ARE the X11 keysym values, which for letters and digits are
 * just ASCII - the X11 backend therefore needs no translation at all, and every
 * other backend maps its own codes onto these when a key arrives.
 *
 * The alternative was letting each backend hand out its own numbers, which is
 * what this used to do: the host then had to spell every key twice, once as
 * XK_w and once as 'W', inside an #ifdef. A key code is part of the engine's
 * API, not an artefact of whatever windowing system happens to be underneath.
 *
 * Letters are lower case; the backend normalises so a shifted 'W' still reads
 * as DAI_KEY_W. */
typedef enum dai_key {
    DAI_KEY_SPACE     = 0x0020,
    DAI_KEY_0         = 0x0030,   /* .. DAI_KEY_9 are 0x30 + digit  */
    DAI_KEY_9         = 0x0039,
    DAI_KEY_A         = 0x0061,   /* .. DAI_KEY_Z are 0x61 + letter */
    DAI_KEY_D         = 0x0064,
    DAI_KEY_E         = 0x0065,
    DAI_KEY_F         = 0x0066,
    DAI_KEY_G         = 0x0067,
    DAI_KEY_Q         = 0x0071,
    DAI_KEY_R         = 0x0072,
    DAI_KEY_S         = 0x0073,
    DAI_KEY_W         = 0x0077,
    DAI_KEY_X         = 0x0078,
    DAI_KEY_Y         = 0x0079,
    DAI_KEY_Z         = 0x007A,

    DAI_KEY_ESCAPE    = 0xFF1B,
    DAI_KEY_TAB       = 0xFF09,
    DAI_KEY_RETURN    = 0xFF0D,
    DAI_KEY_BACKSPACE = 0xFF08,
    DAI_KEY_DELETE    = 0xFFFF,
    DAI_KEY_HOME      = 0xFF50,
    DAI_KEY_LEFT      = 0xFF51,
    DAI_KEY_UP        = 0xFF52,
    DAI_KEY_RIGHT     = 0xFF53,
    DAI_KEY_DOWN      = 0xFF54,
    DAI_KEY_END       = 0xFF57,
    DAI_KEY_F1        = 0xFFBE,
    DAI_KEY_F2        = 0xFFBF,
    DAI_KEY_F3        = 0xFFC0,
    DAI_KEY_F4        = 0xFFC1,
    DAI_KEY_F5        = 0xFFC2,

    /* Modifiers come in pairs because X11 reports them that way. A backend that
     * cannot tell the sides apart - Win32 for a plain shift - sets both. */
    DAI_KEY_SHIFT_L   = 0xFFE1,
    DAI_KEY_SHIFT_R   = 0xFFE2,
    DAI_KEY_CTRL_L    = 0xFFE3,
    DAI_KEY_CTRL_R    = 0xFFE4,
    DAI_KEY_ALT_L     = 0xFFE9,
    DAI_KEY_ALT_R     = 0xFFEA
} dai_key;

/* Minimal input. Pass a dai_key; anything else is undefined but harmless. */
DAI_API int dai_window_key_down(dai_window *w, uint32_t key);

/* Text events, the way the OS actually delivers them: one code point per key
 * PRESS (with the OS's own repeat), shift and dead keys already resolved.
 * dai_window_key_down answers "is it held" - the right question for a camera
 * and the wrong one for a text field, where held means repeating the letter
 * every frame. Fills `out` with up to `max` code points typed since the last
 * poll and returns the count, 0 terminated like dai_ui_input.text. */
DAI_API uint32_t dai_window_text(dai_window *w, uint32_t *out, uint32_t max);
/* Pointer position IN RENDERER PIXELS, not window pixels. The frame is blitted
 * onto the window and stretched to fit it, so those two only agree when the
 * window happens to be exactly the render resolution. Reporting the mouse in
 * the space the host actually drew in is what makes hit testing a gizmo work
 * after someone maximises the window. */
DAI_API int dai_window_mouse(dai_window *w, int *x, int *y, uint32_t *buttons);
/* Wheel notches accumulated since the last call, and resets. Polling a button
 * bit cannot work: a wheel click is a press and a release in the same frame,
 * so a frame that is even slightly late misses it entirely. */
DAI_API float dai_window_wheel(dai_window *w);
DAI_API void dai_window_size(dai_window *w, uint32_t *width, uint32_t *height);

/* The OS clipboard, UTF-8 both ways. _set returns 0 when the clipboard could
 * not be opened; _get returns the number of bytes written (0 when empty or
 * unavailable). Platforms without a bridge yet keep returning 0 and the
 * caller's internal clipboard keeps working, so this never breaks a build. */
DAI_API int  dai_window_clipboard_set(dai_window *w, const char *utf8);
DAI_API uint32_t dai_window_clipboard_get(dai_window *w, char *out, uint32_t max);

/* The system's "open file" dialog, blocking, UTF-8 out. `filter` is a
 * semicolon list of extensions without dots ("png;jpg;jpeg") or NULL for any
 * file; `title` may be NULL. Returns the number of bytes written, 0 when the
 * user cancelled OR when the platform has no dialog - a caller must therefore
 * keep whatever way in it had before, which here is the plain path field.
 *
 * This exists because a path field is not a way to open a file. Nobody knows
 * the full path of their own picture, and on Windows nobody types
 * backslashes into a text box correctly the first time. */
DAI_API uint32_t dai_window_pick_file(dai_window *w, const char *title,
                                      const char *filter, char *out, uint32_t max);

/* The pointer shape. The values ARE dai_ui_cursor_kind's, so a host can pass
 * dai_ui_cursor(ui) straight through without a translation table - the UI is
 * the only thing that knows which widget is under the pointer, and the window
 * is the only thing that can set a system cursor.
 *
 * Cheap to call every frame: the backend only touches the system when the
 * shape actually changes. */
typedef enum dai_cursor {
    DAI_WINDOW_CURSOR_ARROW = 0,
    DAI_WINDOW_CURSOR_TEXT,
    DAI_WINDOW_CURSOR_SIZE_WE,
    DAI_WINDOW_CURSOR_SIZE_NS,
    DAI_WINDOW_CURSOR_SIZE_NWSE,
    DAI_WINDOW_CURSOR_SIZE_NESW,
    DAI_WINDOW_CURSOR_HAND
} dai_cursor;
DAI_API void dai_window_cursor(dai_window *w, int cursor);

/* Mouse look: the pointer disappears, stops being able to leave the window,
 * and dai_window_mouse_delta reports how far it moved since the last frame.
 * This is what every first person game needs and what no host can build from
 * dai_window_mouse alone: an absolute position stops at the edge of the
 * screen, so the player turns until the cursor hits the taskbar and then the
 * world stops turning. Call with on = 0 to give the pointer back (a pause
 * menu, Alt+Tab, Escape). Returns 1 if the backend could do it.
 *
 * The delta is in window pixels and is CONSUMED by the read: calling twice in
 * one frame gives the second caller zero, not the same movement again. */
DAI_API int  dai_window_mouse_capture(dai_window *w, int on);
DAI_API int  dai_window_mouse_captured(dai_window *w);
DAI_API void dai_window_mouse_delta(dai_window *w, int *dx, int *dy);

/* Paints the OS title bar in a colour (0xAABBGGRR, the UI's packing). The one
 * strip of the window the engine does not draw itself is the caption, so a
 * theme that stops at the client area always looks half applied. Only Win32
 * can do this (Windows 11, DWM); every other backend ignores the call. */
DAI_API void dai_window_caption_color(dai_window *w, uint32_t argb);
/* The display's scale factor: 1.0 at 96 dpi, 1.5 at 150%, 2.0 at 200%.
 *
 * A DPI aware program renders in REAL pixels, which is what makes it sharp -
 * and also what makes a 13 px font 13 real pixels tall on a 150% display,
 * i.e. two thirds the size of every other program's text. Sharp and unreadably
 * small is not the goal; sharp at the size the user asked their desktop for
 * is. The host multiplies its interface metrics by this. */
DAI_API float dai_window_dpi_scale(dai_window *w);

/* Was the most recent press a double click? Reads and clears, like the wheel:
 * a double click is two presses and a gap, and the only place that knows the
 * gap was short enough is the window system's own timer. Text fields need it
 * (double click selects the whole value) and polling button state cannot tell
 * you. */
DAI_API int dai_window_double_click(dai_window *w);

/* Files dropped onto the window from the desktop's file manager.
 *
 * Reads and clears, exactly like the wheel and the double click: a drop is one
 * event, and the frame that misses it is the frame the user is looking at.
 * `out` receives the absolute paths, one per line, UTF-8, NUL terminated; the
 * pointer position the drop landed on comes back in *x / *y in CLIENT pixels,
 * because the only thing that can decide which panel was dropped on is the
 * caller. Returns how many paths were written.
 *
 * Win32 (WM_DROPFILES) and X11 (XDND) implement it. Wayland does not yet, and
 * says so by returning 0 - a host that gets 0 simply never sees a drop, which
 * is the same contract the clipboard bridge has. */
DAI_API uint32_t dai_window_dropped_files(dai_window *w, char *out, uint32_t max,
                                          int *x, int *y);

/* ---- post processing ---------------------------------------------------- */

/* The screen space chain that runs AFTER the world and the UI are drawn:
 * vignette, film grain, chromatic aberration, scanlines and a hit flash. The
 * glow of bright light needs linear light and is dai_effects.bloom.
 *
 * It is OFF by default, and that is a deliberate contract rather than a
 * default value: the visual tests and every screenshot in this repository
 * compare pixels against arithmetic, and a renderer that quietly started
 * adding grain would turn all of them red for a reason that is not a bug.
 * Nothing in the frame changes until a host sets `enabled`.
 *
 * Determinism: the grain is seeded from `frame_index`, NOT from the clock.
 * The engine's one rule is state(n+1) = step(state(n), input(n)); a frame that
 * reads the wall clock cannot be replayed, and a recording would grain
 * differently every time it was played back. The same frame_index always
 * produces the same picture.
 *
 * Everything is in 0..1 unless said otherwise. Zero disables an individual
 * effect, so a host can have a vignette without grain by leaving grain at 0. */
typedef struct dai_postfx {
    int   enabled;            /* 0 -> the frame is bit identical to no post-fx at all */

    float vignette;           /* 0..1, how dark the corners go. typical 0.35 */
    float grain;              /* 0..1, noise amplitude. typical 0.04 */
    float aberration;         /* 0..~0.01, radial channel split at the corners */
    float scanlines;          /* 0..1, darkening of every second row. typical 0.1 */
    float lids;               /* 0..1, eyelids closed over the picture, 1 = black */

    /* Colour grade, all changes with 0 = none; see dai_effects. */
    float gamma, lift, contrast, saturation, warmth, tint, split_tone;

    /* A hit flash: colour added over the whole frame, scaled by amount. The
     * host drives amount down over a few frames itself - the renderer has no
     * clock and must not grow one. */
    float flash_color[3];
    float flash_amount;       /* 0 = no flash */

    /* Seeds the grain. The host's own frame counter; anything that counts
     * monotonically works, and the same value twice gives the same picture. */
    uint32_t frame_index;
} dai_postfx;

/* Arms the chain for every following frame. Pass NULL to switch it off.
 *
 * The struct is COPIED, so the caller may keep it on the stack, and it stays
 * in effect until changed - unlike dai_render_world_clip2, which the frame
 * consumes. A host that wants a flash for three frames calls this three times
 * with a falling flash_amount. */
DAI_API void dai_render_postfx(dai_renderer *r, const dai_postfx *fx);

/* ---- frame ------------------------------------------------------------- */

/* The world draws into THIS rectangle of the frame (pixels); the UI pass is
 * unaffected. Default is the whole frame. This is what puts the 3D view
 * INSIDE the scene window instead of behind the whole editor: the host reads
 * the window's body rect, clips the world to it, and sets the camera's aspect
 * to match. */
DAI_API void dai_render_world_clip(dai_renderer *r, float x, float y, float w, float h);

/* A SECOND world view in the same frame - Scene and Game side by side, each
 * with its own rectangle and camera. Arm it per frame before
 * dai_render_frame; the frame consumes and clears it. With no camera2 set the
 * slot keeps last frame's camera, so set both together. */
DAI_API void dai_render_world_clip2(dai_renderer *r, float x, float y, float w, float h);
DAI_API dai_result dai_render_camera2(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                                float fov_deg);

/* Orthographic projection: `half_height` is half the visible height in world
 * units, 0 goes back to perspective. That is the entire 2D mode - the world,
 * the physics and the scene graph stay exactly as they are, only the
 * projection changes. _ortho2 does the same for the second view. */
DAI_API dai_result dai_render_ortho(dai_renderer *r, float half_height);
DAI_API dai_result dai_render_ortho2(dai_renderer *r, float half_height);

DAI_API dai_result dai_render_frame(dai_renderer *r, const dai_render_instance *inst, uint32_t count);
/* A picture gathered from many frames, as film gathers light while the shutter is
 * open: the next frame is number `index`, from 0, of the `count` that make one picture
 * together. Their light is summed before glow, tone curve and look are laid over it,
 * once, with the last of them; before that there is nothing to show or to read back.
 * Every frame looks from beside another part of the pixel, through another spot of the
 * lens when depth_of_field is on, and with noise of its own: edges, blur and noise get
 * smoother with each of them. What the host moves in between is motion blur.
 * 16 frames are a good picture. Stays until changed; count 0 or 1: every frame is a
 * picture. */
DAI_API void dai_render_gather(dai_renderer *r, uint32_t index, uint32_t count);
/* What is left of the noise in soft shadows, dull mirrors and fog lies elsewhere for
 * another number: a film counts its pictures, or the noise would stick to the screen
 * like dirt while the camera moves. The same number gives the same picture. Default 0. */
DAI_API void dai_render_noise(dai_renderer *r, uint32_t number);
/* Motion blur of the next frame. `earlier` holds the things it is going to draw, in the
 * same order, as they stood in the last one; what bends has its joints of then beside
 * those of now in dai_render_joints(). Without them only the camera moves, whose way the
 * renderer knows by itself. `seconds` have passed since then, for rain and particles;
 * 0 = these are not smeared. `share`, 0..1, is the part of the way everything is smeared
 * along: half of it before and half of it behind the place it is drawn at. Below 0 the
 * effect motion_blur says so. Between two frames of a gathered picture 1 leaves no gap. */
DAI_API void dai_render_motion(dai_renderer *r, const dai_render_instance *earlier, uint32_t count,
                               float seconds, float share);
/* Stands for a frame that is not drawn: the way of the next one begins at the camera as it is set now. */
DAI_API void dai_render_motion_begins(dai_renderer *r);
/* A finished picture of a scene that stands still, for photos: temporal
 * antialiasing adds up several frames, this draws as many as it takes. Without
 * it the same as dai_render_frame. Forgets what was drawn before, so the same
 * scene always gives the same picture. */
DAI_API dai_result dai_render_still(dai_renderer *r, const dai_render_instance *inst, uint32_t count);

/* ---- another view of the scene on a display: a television, a monitor, a mirror
 * that is none. It is taken before the frame it is seen in and shares the frame's
 * buffers, so it is never larger than the frame; what the camera of the frame has in
 * the way of effects over several pictures it does without. */
typedef struct dai_side_view {
    uint32_t width, height;     /* of the picture that is taken                  */
    int      scene;             /* 0: nothing but `background` and the UI        */
    int      alone;             /* 1: only the instances and lamps, no sky, land,
                                 * air or particles; `background` around them    */
    dai_vec3 background;        /* as it is displayed, 0..1                      */
    dai_vec3 eye, target, up;
    float    fov, nearest, farthest;
    float    shift, shift_right; /* as dai_render_lens_shift, `shift` is up       */
    uint32_t number;            /* the same for the same camera in every frame:
                                 * the shadows it sees can then be kept          */
} dai_side_view;

/* One of the displays that show it. */
typedef struct dai_screen_look {
    dai_texture display;
    float brightness;           /* 1 = as it was taken                           */
    float tube;                 /* 0..1, how much of a picture tube it is        */
    float seconds;              /* a tube flickers and hums with it              */
} dai_screen_look;

/* The view once, developed for each of its displays. A UI given before belongs to this
 * picture and is gone afterwards; its coordinates are pixels of the view. */
DAI_API dai_result dai_render_side_view(dai_renderer *r, const dai_side_view *view, const dai_render_instance *inst,
                                        uint32_t count, const dai_screen_look *screens, uint32_t screen_count);

/* Re-creates the render targets at a new size.
 *
 * The frame is blitted onto the window and stretched to fit it, so a renderer
 * that keeps a fixed resolution while the window changes shows a picture of the
 * wrong shape and the wrong sharpness - a 16:9 frame smeared across a 21:9
 * screen, with 17 pixel text scaled up until it is a smear of white. A host
 * with a resizable window should call this whenever dai_window_size changes.
 *
 * Costs a device idle and three image allocations, so call it on the size
 * actually changing, not every frame. Returns DAI_OK, or DAI_ERR_OUT_OF_MEMORY
 * with the previous size still working. */
DAI_API dai_result dai_render_resize(dai_renderer *r, uint32_t width, uint32_t height);

/* The last picture, now: waits until it is drawn. */
DAI_API dai_result dai_render_readback(dai_renderer *r, uint8_t *rgba, size_t size);
/* The same in two halves, so that the next pictures are drawn while this one is still on
 * its way: _begin after its last frame, _end when it is needed. Up to DAI_READBACKS can be
 * on their way and come out in the order they went in; dai_render_readback() fails while
 * there are any. */
#define DAI_READBACKS 4
DAI_API dai_result dai_render_readback_begin(dai_renderer *r);
DAI_API dai_result dai_render_readback_end(dai_renderer *r, uint8_t *rgba, size_t size);
DAI_API uint32_t   dai_render_readback_waiting(const dai_renderer *r);
DAI_API dai_result dai_render_write_ppm(dai_renderer *r, const char *path);
DAI_API dai_result dai_render_write_png(dai_renderer *r, const char *path); /* zlib-free, stored deflate */

DAI_API uint32_t    dai_render_width(dai_renderer *r);
DAI_API uint32_t    dai_render_height(dai_renderer *r);
/* A player watches: with DAI_RESOLUTION_AUTO a GPU that is too slow for 60 pictures a
 * second draws the scene with fewer lines and magnifies it. Off by default, so tools,
 * tests and films get the same picture on every machine. */
DAI_API void        dai_render_realtime(dai_renderer *r, int on);
DAI_API int         dai_render_is_realtime(const dai_renderer *r);
/* The lines the scene of the last frame was drawn with. */
DAI_API uint32_t    dai_render_scene_height(dai_renderer *r);
DAI_API double      dai_render_last_ms(dai_renderer *r);
/* Time the GPU spent on a frame, without the CPU's share and without waiting: of
 * the newest frame it has finished, usually the one before the last. Reading the
 * picture back makes that the last one. -1 before the first, and when the device
 * cannot measure it. */
DAI_API double      dai_render_last_gpu_ms(dai_renderer *r);
/* The same time pass by pass, in the order they ran: the name of pass `index`
 * and its milliseconds, NULL past the last one. The passes add up to
 * dai_render_last_gpu_ms. */
DAI_API const char *dai_render_gpu_pass(dai_renderer *r, uint32_t index, double *ms);
DAI_API uint32_t    dai_render_last_draws(dai_renderer *r);
DAI_API const char *dai_render_last_error(dai_renderer *r);
/* 1 once the graphics card has given up: no later frame can succeed, only a new
 * renderer. dai_render_last_error() says why. */
DAI_API int         dai_render_lost(dai_renderer *r);

/* While the world stands still (a pause): light bounced live keeps what it has.
 * New rays could only add their noise, which a still picture shows as flicker. */
DAI_API void        dai_render_hold_light(dai_renderer *r, int hold);
/* The world of the last frame again, not drawn a second time, under what
 * dai_render_ui() was handed since. Only after a frame drawn while the light was
 * held; else, and after a resize, DAI_ERR_STATE: draw a whole one. */
DAI_API dai_result  dai_render_kept_frame(dai_renderer *r);

#ifdef __cplusplus
}
#endif

#endif /* DAI_RENDER_H */
