// The light of a scene, computed once: what `light.bake` writes and the game
// shows. Plain data, no renderer.
//
// Unit everywhere: irradiance / pi, so a white matte surface shows the value
// itself. That is what the shader's sun and lamps add up in as well.
#ifndef DAI_BAKED_LIGHT_HPP
#define DAI_BAKED_LIGHT_HPP

#include "daidalos.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dailight {

/* Vertices of a source mesh with a second UV set. A seam doubles a vertex, so
 * every new one names the old one it came from. */
struct ChartedMesh {
    struct Level {
        std::vector<uint32_t> source;
        std::vector<float>    uv;           /* pairs, 0..1 within the object's rectangle */
        std::vector<uint32_t> idx;
    };
    std::vector<Level> levels;              /* levels of detail, finest first */
};

/* One drawn piece of one scene node and its rectangle in the light map. The
 * transform is the one it had while baking: once it moves, the light is wrong. */
struct LitPart {
    uint32_t node = 0, part = 0;
    uint32_t mesh = 0;                      /* BakedLight::meshes */
    uint32_t source_triangles = 0;          /* of the mesh it was baked for */
    dai_vec3 position{}, scale{};
    dai_quat rotation{ 0, 0, 0, 1 };
    float    uv_scale[2] = {}, uv_offset[2] = {};
    uint32_t page = 0;
};

/* Indirect light at points in the air: per colour the mean radiance and the
 * mean of radiance times direction. x runs fastest, then y, then z. */
struct ProbeGrid {
    uint32_t count[3] = {};
    dai_vec3 origin{};                      /* of probe 0,0,0 */
    float    spacing = 0;
    std::vector<float> values;              /* 12 per probe: r(dx,dy,dz,mean) g(..) b(..) */

    size_t size() const { return (size_t)count[0] * count[1] * count[2]; }
};

/* What one group of lamps and glowing things adds, kept apart so it can be
 * dimmed while the game runs (docs/LIGHTING.md). Laid out like the plain map and
 * probes; no direction. */
struct LightGroup {
    std::string name;
    float power = 0;                        /* summed intensity of its lamps as baked */
    std::vector<uint32_t> irradiance;       /* RGB9E5, page after page */
    std::vector<float>    probes;           /* 12 per probe, as ProbeGrid::values */
};

/* What the user asked for; kept, so that the next bake asks for the same. */
struct BakeSettings {
    float    texels_per_metre = 10;
    uint32_t samples = 256;         /* rays per texel of the last bounce */
    uint32_t bounces = 4;
    float    probe_spacing = 0;     /* metres, 0 = by the size of the scene */
};

struct BakedLight {
    uint64_t key = 0;                       /* digest of everything it was made from */
    BakeSettings settings;
    uint32_t page_size = 0, pages = 0;
    std::vector<uint32_t> irradiance;       /* RGB9E5, page after page */
    std::vector<uint8_t>  direction;        /* RGBA8: where it comes from; a = share it has on
                                             * the unperturbed surface, see baked_light.glsl */
    std::vector<ChartedMesh> meshes;
    std::vector<LitPart>     parts;
    ProbeGrid probes;
    std::vector<LightGroup> groups;         /* none of them is in the arrays above */
};

/* Shared exponent colour, exact on every machine. Negative and huge values are
 * clamped to what the format holds. */
uint32_t pack_rgb9e5(const float rgb[3]);
void     unpack_rgb9e5(uint32_t packed, float rgb[3]);

std::vector<uint8_t> write_light(const BakedLight &light);
/* false for a file of another version or a damaged one; `error` says which. */
bool read_light(const uint8_t *data, size_t size, BakedLight *out, std::string *error);

/* "scenes/room.scene" -> "scenes/room.light" */
std::string light_path(const std::string &scene_path);

} // namespace dailight

#endif
