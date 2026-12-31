/*
 * glTF 2.0 / GLB import.
 *
 * The whole point: Blender -> engine in one step, no shader graph, no baking,
 * no exporter plugin. Export a .glb from Blender, load it here, draw it. What
 * comes across is exactly what the format guarantees:
 *
 *   meshes      indexed triangles, position / normal / uv
 *   materials   metallic-roughness: base colour, ORM, normal, emissive
 *   textures    PNG or baseline JPEG, embedded in the GLB or next to the .gltf
 *   nodes       the transform hierarchy, flattened to world space TRS
 *
 * Anything a Principled BSDF can express through glTF arrives; anything it
 * cannot (procedural node graphs) has to be baked to a map in Blender, which
 * is a Blender problem and not an engine problem. See docs/MATERIALS.md.
 *
 * The importer is written from scratch: its own JSON parser, its own base64,
 * its own PNG decode. No tinygltf, no cgltf, no stb.
 */
#ifndef DAI_GLTF_H
#define DAI_GLTF_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef DAI_MODEL_FWD
#define DAI_MODEL_FWD
typedef struct dai_model dai_model;
#endif

/* One drawable piece: a mesh, its material, and where it sits.
 *
 * Two transforms on purpose. `position/rotation/scale` are in the MODEL's
 * space - flattened, ready to draw, and what most callers want. `parent` plus
 * `local_*` keep the structure the artist built: in Blender a crate with a lid
 * parented to it arrives as two pieces, the lid pointing at the crate, and its
 * local transform is the one you animate when the lid opens.
 *
 * `parent` indexes this same node array, or -1 for a root. A group node with
 * no mesh of its own produces no piece, so the parent link skips it and points
 * at the nearest ancestor that does draw something. */
typedef struct dai_model_node {
    dai_mesh     mesh;
    dai_material material;
    dai_vec3     position;        /* model space */
    dai_quat     rotation;
    dai_vec3     scale;
    int32_t      parent;          /* index into the node array, -1 = root */
    dai_vec3     local_position;  /* relative to `parent`, or model space */
    dai_quat     local_rotation;
    dai_vec3     local_scale;
    /* The mesh's own bounding box, in MESH space - before this node's scale,
     * so a collision shape is (bounds * scale). Not the model's bounds: those
     * cover everything and would give every piece the same box. */
    dai_vec3     bounds_min;
    dai_vec3     bounds_max;
    char         name[64];
} dai_model_node;

typedef struct dai_animation_info {
    char  name[64];
    float duration;      /* seconds */
    uint32_t channels;
} dai_animation_info;

typedef struct dai_model_info {
    uint32_t nodes;
    uint32_t meshes;
    uint32_t materials;
    uint32_t textures;
    uint32_t triangles;
    uint32_t vertices;
    uint32_t animations;
    uint32_t skins;
    uint32_t joints;      /* total joint matrices the model needs */
    dai_vec3 bounds_min;
    dai_vec3 bounds_max;
} dai_model_info;

/* Loads .glb or .gltf. Meshes, textures and materials are created inside the
 * renderer, so the returned model only holds handles. Returns NULL on error
 * and fills `err`. */
DAI_API dai_model *dai_gltf_load(dai_renderer *r, const char *path, char *err, size_t err_len);

/* Reads a file the glTF references by URI - a .bin buffer or an external PNG.
 * Return 1 and hand out bytes that stay valid until the call that asked for
 * them returns, or 0 if it does not exist. */
typedef int (*dai_gltf_read_fn)(const char *uri, const void **out_bytes,
                                size_t *out_size, void *user);

/* The same import, from bytes the caller already has. This is what an asset
 * cache uses: it has read the file through its own mounts (a folder, a pack),
 * and there is no path left to hand over. `sidecar` resolves external buffers
 * and images; pass NULL for a self contained .glb. */
DAI_API dai_model *dai_gltf_load_memory(dai_renderer *r, const void *bytes, size_t size,
                                        dai_gltf_read_fn sidecar, void *user,
                                        char *err, size_t err_len);

/* Announces every picture of these bytes (dai_render_texture_announce), so that several models
 * can be decoded side by side before the first one is loaded. */
DAI_API void dai_gltf_announce(dai_renderer *r, const void *bytes, size_t size,
                               dai_gltf_read_fn sidecar, void *user);
/* The same with dai_render_texture_keep, from any thread, one picture at a time. `go_on` is asked
 * before each and may be NULL. */
DAI_API void dai_gltf_keep_pictures(const dai_renderer *r, const void *bytes, size_t size, dai_gltf_read_fn sidecar,
                                    int (*go_on)(void *user), void *user);

/* ---- geometry without a renderer ---------------------------------------- */

/* One primitive's triangles, on the CPU. What a TOOL needs: a fracture baker
 * has to cut the mesh, and cutting something that only exists as a handle
 * inside the renderer is not possible. */
typedef struct dai_mesh_data {
    dai_vertex *vertices;
    uint32_t    vertex_count;
    uint32_t   *indices;
    uint32_t    index_count;
    char        name[64];        /* the mesh's name, not the node's */
} dai_mesh_data;

/* Reads every triangle primitive out of a .glb or .gltf and hands back plain
 * arrays. No renderer, no textures, no materials, no node hierarchy - the
 * transform each primitive ends up under is the caller's problem, which is
 * exactly right for a tool that works in the mesh's own space.
 *
 * Returns how many primitives the file has; fills up to `max`. Free what was
 * filled with dai_gltf_free_geometry. External .bin buffers are NOT resolved:
 * pass a self contained .glb. */
DAI_API uint32_t dai_gltf_read_geometry(const void *bytes, size_t size,
                                        dai_mesh_data *out, uint32_t max,
                                        char *err, size_t err_len);
DAI_API void     dai_gltf_free_geometry(dai_mesh_data *m, uint32_t count);

/* ---- writing ------------------------------------------------------------ */

typedef struct dai_mesh_write {
    const dai_vertex *vertices;
    uint32_t          vertex_count;
    const uint32_t   *indices;
    uint32_t          index_count;
    const char       *name;       /* becomes both the mesh and the node name */
} dai_mesh_write;

/* Writes a self contained .glb: positions, normals and indices, one node per
 * mesh at the identity transform. No materials, no textures, no hierarchy - a
 * tool that produces geometry should not be inventing a scene.
 *
 * This exists because a baker has to hand its output back in the format the
 * engine already reads. Written through a temp file and renamed, so an
 * interrupted bake cannot destroy the previous result. */
DAI_API dai_result dai_gltf_write(const char *path, const dai_mesh_write *meshes,
                                  uint32_t count, char *err, size_t err_len);
DAI_API void       dai_model_free(dai_model *m);
/* Frees the model AND everything the import created inside the renderer: its
 * meshes, its textures, its materials. Nothing else owns those handles, so a
 * host that reloads a model wants this rather than dai_model_free - otherwise
 * every reload leaks a full copy of the geometry.
 *
 * Every handle the model handed out is dead afterwards. Anything still drawing
 * with one must be updated first; the asset layer rebuilds those nodes. */
DAI_API void       dai_model_release(dai_renderer *r, dai_model *m);

DAI_API dai_model_info        dai_model_get_info(const dai_model *m);
DAI_API uint32_t              dai_model_node_count(const dai_model *m);
DAI_API const dai_model_node *dai_model_node_at(const dai_model *m, uint32_t index);
/* By the name of the object, or else of the material: the parts of one mesh, as a
 * recipe makes them (docs/MODELLING.md), have no other name. */
DAI_API const dai_model_node *dai_model_find(const dai_model *m, const char *name);
/* The name of the material the node at `index` wears, "" without one. */
DAI_API const char           *dai_model_material_name(const dai_model *m, uint32_t index);

/* A material of the model whose name is that of a .daimat ("snow.daimat") is a
 * wish: whoever knows the project's materials hands that one over, so the snow on
 * a roof is the snow of the ground. `find` answers 0 for what it does not have;
 * the model then keeps the look it brought along. Answers how many were found. */
typedef dai_material (*dai_model_material_fn)(const char *name, void *user);
DAI_API uint32_t dai_model_wear_shared(dai_model *m, dai_model_material_fn find, void *user);

/* ---- animation ---------------------------------------------------------- */

DAI_API uint32_t           dai_model_animation_count(const dai_model *m);
DAI_API dai_animation_info dai_model_animation_at(const dai_model *m, uint32_t index);
/* What a clip says about walking: `speed` (x, z) in m/s it has to travel with, and one byte per
 * evenly spaced frame with the planted feet (1 left, 2 right). 0: no such clip. */
DAI_API int dai_model_animation_gait(const dai_model *m, uint32_t index, float speed[2], const uint8_t **contacts,
                                     uint32_t *frames);

/* Poses the model: samples the animation at `time` (looping unless the clip
 * says it runs once: then it holds its ends), recomputes the
 * node hierarchy and writes the joint matrices for every skin into `joints`
 * as column major 4x4 floats. Returns how many matrices were written.
 *
 * Pass animation = -1 for the bind pose. Feed the result to
 * dai_render_joints(); dai_model_instances then references it automatically. */
DAI_API uint32_t dai_model_pose(dai_model *m, int animation, float time,
                                float *joints, uint32_t max_joints);

/* Cross fades two clips. weight 0 = a, 1 = b; translations and scales are
 * linear, rotations slerp. This is what makes a walk turn into a run without
 * the character snapping - and it is the smallest useful blend: everything
 * else (state machines, layers, additive) is built out of repeated calls. */
DAI_API uint32_t dai_model_pose_blend(dai_model *m, int anim_a, float time_a,
                                      int anim_b, float time_b, float weight,
                                      float *joints, uint32_t max_joints);

/* ---- the raw clip data, for the animation layer -------------------------
 *
 * dai_model_pose above is the whole player in one call: one clip, looping, at
 * a time. That is enough for a turntable and not enough for a game, where the
 * question is "fade this into that, and tell me when the foot lands". The
 * layer that answers it is dai_anim.h, and what it needs from the importer is
 * the data, not another opinion about how to play it.
 *
 * So: the channels come out as plain arrays, and the pose goes back in as
 * plain arrays. The importer keeps knowing nothing about the player - which is
 * why dai_gltf.o still links into a tool that has no animation system. */

typedef struct dai_animation_channel {
    int32_t      node;           /* target NODE index in this model's hierarchy */
    uint32_t     path;           /* 0 translation, 1 rotation (xyzw), 2 scale   */
    uint32_t     interpolation;  /* 0 LINEAR, 1 STEP, 2 CUBICSPLINE             */
    uint32_t     keys;
    const float *times;          /* `keys` timestamps, ascending                */
    const float *values;         /* keys * comps, and keys * comps * 3 when     */
                                 /* interpolation is CUBICSPLINE (in, v, out)   */
} dai_animation_channel;

DAI_API uint32_t dai_model_animation_channel_count(const dai_model *m, uint32_t animation);
/* Points `out` at the model's own arrays - valid until the model is freed.
 * Returns 1, or 0 if the animation or channel does not exist. */
DAI_API int      dai_model_animation_channel_at(const dai_model *m, uint32_t animation,
                                                uint32_t channel, dai_animation_channel *out);

/* How many nodes the transform hierarchy has. This is the size of a pose
 * array: channel targets are node indices, so there is no mapping table
 * anywhere between the importer and the player. */
DAI_API uint32_t dai_model_hierarchy_count(const dai_model *m);

/* Name and parent (-1 = root) of a hierarchy node. 1 = filled. */
DAI_API int dai_model_hierarchy_node(const dai_model *m, uint32_t index, const char **name, int32_t *parent);

/* The local transforms of a clip at a time (10 floats per node, looping unless it runs once), the
 * rest pose for animation < 0: what dai_model_pose_local takes, to be changed first. */
DAI_API uint32_t dai_model_sample(dai_model *m, int animation, float time, float *trs, uint32_t max_nodes);

/* The rest pose: every node's local transform as the file has it, 10 floats
 * per node (tx ty tz | rx ry rz rw | sx sy sz - the layout of dai_anim_trs).
 * Nodes stored as a matrix are decomposed, which loses shear; glTF allows it,
 * Blender does not write it, and an animated node is TRS by definition.
 * Returns the node count and fills up to `max_nodes`. */
DAI_API uint32_t dai_model_rest_pose(const dai_model *m, float *trs, uint32_t max_nodes);

/* Poses the model from local transforms the caller computed - the same 10
 * floats per node - and writes the joint matrices, column major, exactly like
 * dai_model_pose(). Rigid pieces follow their node too, so a prop parented to
 * a hand moves with it.
 *
 * This is the seam between the animation system and the skinning pipeline:
 * everything above it is blending, everything below it is matrices. */
DAI_API uint32_t dai_model_pose_local(dai_model *m, const float *trs, uint32_t node_count,
                                      float *joints, uint32_t max_joints);

/* Where the node (a joint, mostly) of that name is in model space, posed by
 * `animation` at `time`; -1 is the rest pose. 0: the model has no such node. */
DAI_API int dai_model_node_position(dai_model *m, const char *name, int animation, float time, float position[3]);

/* How thick the skin is around the node's bone, from what it alone holds in the rest
 * pose; 0: the node moves no skin. */
DAI_API float dai_model_node_radius(const dai_model *m, uint32_t node);

/* The box around the skin in that pose, in model space. info.bounds_* are those of the
 * rest pose, arms spread. 0: the model has no skin. */
DAI_API int dai_model_pose_bounds(dai_model *m, int animation, float time, dai_vec3 *lo, dai_vec3 *hi);

/* What stands for the skin in that pose, moved as dai_model_instances would: one box for
 * every joint it follows, so an arm that reaches out does not fill the room above it.
 * Returns how many were written. */
typedef struct dai_model_box {
    dai_vec3 centre;
    dai_quat rotation;
    dai_vec3 half;
} dai_model_box;
DAI_API uint32_t dai_model_pose_boxes(dai_model *m, int animation, float time, dai_vec3 offset, dai_quat rotation,
                                      float scale, dai_model_box *out, uint32_t max);

/* ---- faces ---------------------------------------------------------------
 *
 * The morph targets of all meshes, counted once by name ("jawOpen", "viseme_aa").
 * dai_model_face() writes one weight per shape as the clip has them at `time`, all
 * zero for one that says nothing (or animation -1), and returns how many. Hand them to
 * dai_render_faces() (dai_morph.h) and point the instances' `face` at them. */
DAI_API uint32_t    dai_model_shape_count(const dai_model *m);
DAI_API const char *dai_model_shape_name(const dai_model *m, uint32_t index);
DAI_API uint32_t    dai_model_face(const dai_model *m, int animation, float time,
                                   float *weights, uint32_t max);

/* Fills render instances for the whole model, transformed by an offset,
 * a uniform scale and a rotation. Returns how many were written. */
DAI_API uint32_t dai_model_instances(const dai_model *m, dai_render_instance *out, uint32_t max,
                                     dai_vec3 offset, dai_quat rotation, float scale);

#ifdef __cplusplus
}
#endif

#endif /* DAI_GLTF_H */
