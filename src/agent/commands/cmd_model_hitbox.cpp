// model.hitbox - fit the simplest hitbox to a model and look at it.
#include "../contact_sheet.hpp"
#include "../model_stage.hpp"
#include "../registry.hpp"

#include "../check/model_file.hpp"
#include "../hitbox/box_fit.hpp"
#include "../hitbox/model_hitbox.hpp"

#include "dai_gltf_scene.hpp"
#include "dai_temp_dir.hpp"

namespace daiagent {
namespace {

const int PICTURE_WIDTH = 480, PICTURE_HEIGHT = 360;
const float EDGE = 0.008f;                 // thickness of a drawn hitbox edge
const StageShot VIEWS[] = { { 30, 15, -1, 0 }, { 0, 0, -1, 0 }, { 90, 0, -1, 0 }, { 45, 60, -1, 0 } };

struct Mesh {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
};

void add_box(Mesh *m, const float lo[3], const float hi[3]) {
    static const int FACES[6][4] = { { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 },
                                     { 0, 2, 3, 1 }, { 4, 5, 7, 6 } };
    static const float NORMALS[6][3] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
    for (int f = 0; f < 6; ++f) {
        const uint32_t first = (uint32_t)m->vertices.size();
        for (int c : FACES[f]) {
            dai_vertex v{};
            v.position = { c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2] };
            v.normal = { NORMALS[f][0], NORMALS[f][1], NORMALS[f][2] };
            m->vertices.push_back(v);
        }
        m->indices.insert(m->indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
    }
}

// The twelve edges of a shape's box.
void add_frame(Mesh *m, const dai_compound_part &p) {
    const float half[3] = { p.half_extent.x, p.shape == DAI_SHAPE_SPHERE ? p.half_extent.x : p.half_extent.y,
                            p.shape == DAI_SHAPE_BOX ? p.half_extent.z : p.half_extent.x };
    const float mid[3] = { p.offset.x, p.offset.y, p.offset.z };
    for (int axis = 0; axis < 3; ++axis)
        for (int corner = 0; corner < 4; ++corner) {
            float lo[3], hi[3];
            for (int k = 0; k < 3; ++k) {
                const bool far = corner & (k == (axis + 1) % 3 ? 1 : 2);
                const float at = mid[k] + (far ? half[k] : -half[k]);
                lo[k] = k == axis ? mid[k] - half[k] : at - EDGE;
                hi[k] = k == axis ? mid[k] + half[k] : at + EDGE;
            }
            add_box(m, lo, hi);
        }
}

// The model in grey with its hitbox in red, as one file to photograph.
bool write_preview(const daicheck::ModelFile &model, const std::vector<dai_compound_part> &parts,
                   const std::string &path, std::string *error) {
    Mesh body, frames;
    for (const daicheck::ModelPart &p : model.parts) {
        const uint32_t first = (uint32_t)body.vertices.size();
        for (const daimodel::V3 &v : p.mesh.pos) {
            dai_vertex out{};
            out.position = { (float)v.x, (float)v.y, (float)v.z };
            out.normal = { 0, 1, 0 };
            body.vertices.push_back(out);
        }
        for (uint32_t i : p.mesh.idx) body.indices.push_back(first + i);
    }
    for (const dai_compound_part &p : parts) add_frame(&frames, p);
    daigltf::Scene scene;
    daigltf::Material grey, red;
    grey.name = "model"; grey.base_color[0] = grey.base_color[1] = grey.base_color[2] = 0.35f;
    red.name = "hitbox"; red.base_color[1] = red.base_color[2] = 0; red.emissive[0] = 1;
    scene.materials = { grey, red };
    daigltf::Mesh mesh;
    mesh.name = "preview";
    const Mesh *both[] = { &body, &frames };
    for (int i = 0; i < 2; ++i) {
        daigltf::Primitive primitive;
        primitive.vertices = both[i]->vertices.data();
        primitive.vertex_count = (uint32_t)both[i]->vertices.size();
        primitive.indices = both[i]->indices.data();
        primitive.index_count = (uint32_t)both[i]->indices.size();
        primitive.material = i;
        mesh.primitives.push_back(primitive);
    }
    scene.meshes.push_back(mesh);
    daigltf::Node node;
    node.name = "preview";
    node.mesh = 0;
    scene.nodes.push_back(node);
    return daigltf::write_glb(path.c_str(), scene, error);
}

Result picture(const std::string &glb, const std::vector<dai_compound_part> &parts, const std::string &out) {
    daicheck::ModelFile model;
    std::string error;
    dai::TempDir folder("dai-hitbox-");
    if (!folder.ok() || !daicheck::read_model(glb, &model) ||
        !write_preview(model, parts, folder.file("preview.glb"), &error))
        return Result::fail(code::IO, "cannot prepare the picture " + error);
    ModelStage stage;
    if (!stage.open(folder.file("preview.glb"), PICTURE_WIDTH, PICTURE_HEIGHT, &error))
        return Result::fail(code::RENDER, error);
    ContactSheet sheet(stage.width(), stage.height(), std::size(VIEWS), 2);
    std::vector<uint8_t> tile;
    for (size_t i = 0; i < std::size(VIEWS); ++i) {
        if (!stage.draw(VIEWS[i], tile)) return Result::fail(code::RENDER, "cannot read the picture back");
        sheet.place(i, tile);
    }
    return sheet.write(out) ? Result() : Result::fail(code::IO, "cannot write " + out);
}

Result model_hitbox(const Args &args) {
    const std::string glb = args.str("model");
    std::vector<dai_compound_part> parts;
    std::string error;
    Json out = Json::object();
    if (args.flag("off", false)) {
        daihitbox::remove_hitbox(glb);
        out.set("shapes", 0);
        return Result::success(out);
    }
    const float tolerance = (float)args.num("tolerance", daihitbox::DEFAULT_TOLERANCE);
    if (tolerance < 0.01f || tolerance > 1) return Result::fail(code::BAD_PARAM, "tolerance is 0.01..1 metres");
    if (!daihitbox::write_hitbox(glb, tolerance, &parts, &error)) return Result::fail(code::IO, error);
    out.set("shapes", (int)parts.size());
    if (args.has("out")) {
        Result drawn = picture(glb, parts, args.str("out"));
        if (!drawn.ok) return drawn;
        out.set("image", args.str("out"));
    }
    return Result::success(out);
}

void register_model_hitbox_commands() {
    add_command({ "model.hitbox",
                  "Fits the fewest boxes (or one round shape) to a .glb; nodes with a body then bump like it looks.",
                  { { "model", STRING, true, ".glb file" },
                    { "tolerance", NUMBER, false, "metres the shapes may be off (default 0.06)" },
                    { "out", STRING, false, "PNG of the model with its hitbox" },
                    { "off", BOOLEAN, false, "remove the hitbox again (decoration)" } },
                  model_hitbox, true });
}

DAI_COMMAND_MODULE(register_model_hitbox_commands)

}  // namespace
}  // namespace daiagent
