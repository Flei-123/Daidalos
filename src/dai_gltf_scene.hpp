// A whole glTF scene as plain data, and the one writer for it. The C function
// dai_gltf_write() (include/dai_gltf.h) is the geometry-only shorthand; the
// modelling core fills in materials, a skeleton and clips.
#ifndef DAI_GLTF_SCENE_HPP
#define DAI_GLTF_SCENE_HPP

#include "dai_gltf.h"

#include <string>
#include <vector>

namespace daigltf {

/* What a material's extras call each dai_nature. */
constexpr int NATURE_COUNT = 6;
inline const char *const NATURE_NAMES[NATURE_COUNT] = { "", "skin", "eye", "hair", "cloth", "mouth" };

struct Material {
    std::string name;
    float base_color[3] = { 1, 1, 1 };
    float metallic = 0, roughness = 1;
    float emissive[3] = { 0, 0, 0 };
    /* indices into Scene::images, -1 = none */
    int base_image = -1, orm_image = -1, normal_image = -1, emissive_image = -1;
    bool  orm_has_occlusion = true;   /* red of the ORM map is occlusion, not padding */
    float alpha_cutoff = 0;      /* above 0: cut out where the base map's alpha is lower */
    float transparency = 0;      /* above 0: glass, KHR_materials_transmission */
    float thickness = 0;         /* metres of glass, KHR_materials_volume */
    float refraction = 1.5f;     /* KHR_materials_ior */
    float translucency = 0;      /* above 0: leaves, KHR_materials_diffuse_transmission */
    float charred = 0, embers = 0;   /* burnt wood; the alpha of the ORM map says where */
    int nature = 0;                  /* dai_nature */
    float moisture = 0;
    bool double_sided = false;
};

/* What one morph target does to a primitive. */
struct Shape {
    std::vector<uint32_t> vertices;    /* rising */
    std::vector<float>    moves, turns; /* three each */
};

struct Primitive {
    const dai_vertex *vertices = nullptr;
    uint32_t          vertex_count = 0;
    const uint32_t   *indices = nullptr;
    uint32_t          index_count = 0;
    int               material = -1;
    bool              uv = false;      /* write TEXCOORD_0 */
    bool              skinned = false; /* write JOINTS_0 and WEIGHTS_0 */
    std::vector<Shape> shapes;         /* one per Mesh::shape_names, or none */
};

struct Mesh {
    std::string            name;
    std::vector<Primitive> primitives;
    std::vector<std::string> shape_names;
};

struct Node {
    std::string name;
    int         parent = -1;
    int         mesh = -1, skin = -1;
    float       translation[3] = { 0, 0, 0 };
    float       rotation[4] = { 0, 0, 0, 1 };   /* quaternion x, y, z, w */
    /* Coarser versions of this node, finest first (MSFT_lod). Each is drawn
     * once the model covers less of the view height than its lod_screen. */
    std::vector<int>   lods;           /* node indices */
    std::vector<float> lod_screen;
};

struct Skin {
    std::vector<int>   joints;         /* node indices                    */
    std::vector<float> inverse_bind;   /* 16 floats per joint, column major */
};

struct Channel {
    int                node = 0;
    int                path = 0;       /* 0 translation, 1 rotation (quaternion), 2 a weight per shape of the node's mesh */
    std::vector<float> times, values;
};

struct Animation {
    std::string          name;
    std::vector<Channel> channels;
    std::string          extras;    /* a JSON value, written as it is */
};

struct Scene {
    std::vector<std::vector<uint8_t>> images;      /* PNG or JPEG files */
    std::vector<Material>             materials;
    std::vector<Mesh>                 meshes;
    std::vector<Node>                 nodes;
    std::vector<Skin>                 skins;
    std::vector<Animation>            animations;
};

/* The bytes of a self contained .glb. */
std::vector<uint8_t> glb_bytes(const Scene &scene);
/* The same as a file, written through a temp file and renamed. */
bool write_glb(const char *path, const Scene &scene, std::string *err);

} // namespace daigltf

#endif
