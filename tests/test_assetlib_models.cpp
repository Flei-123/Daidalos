// Finished models from a library: glTF files made up in here, the net is a
// table of answers, so it runs without one.
//
//   ./build/test_assetlib_models

#include "assetlib/install.hpp"
#include "assetlib/licences.hpp"
#include "dai_file.hpp"
#include "dai_gltf_mesh.hpp"
#include "dai_png.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace fs = std::filesystem;
using daiasset::Bytes;

const std::string PROJECT = "build/assetlib_models_test";
const std::string API = "https://api.polyhaven.com/", DL = "https://dl.polyhaven.org/";
const uint32_t EDGE = 32;

struct Net {
    std::map<std::string, Bytes> pages;
    void text(const std::string &url, const std::string &body) { pages[url] = Bytes(body.begin(), body.end()); }
    daiasset::Fetch fetch() const {
        return [this](const std::string &url, Bytes *body, std::string *why) {
            const auto page = pages.find(url);
            if (page == pages.end()) { *why = "404 " + url; return false; }
            *body = page->second;
            return true;
        };
    }
};

Bytes flat(uint8_t r, uint8_t g, uint8_t b) {
    Bytes rgba;
    for (uint32_t i = 0; i < EDGE * EDGE; ++i) rgba.insert(rgba.end(), { r, g, b, 255 });
    return daiimg::encode_png_rgb(rgba.data(), EDGE, EDGE);
}

/* White in the middle, black around it. */
Bytes leaf_opacity() {
    Bytes rgba;
    for (uint32_t i = 0; i < EDGE * EDGE; ++i) {
        const uint32_t x = i % EDGE, y = i / EDGE;
        const uint8_t v = x >= 8 && x < 24 && y >= 8 && y < 24 ? 255 : 0;
        rgba.insert(rgba.end(), { v, v, v, 255 });
    }
    return daiimg::encode_png_rgb(rgba.data(), EDGE, EDGE);
}

/* A grid of side x side quads, one metre wide: rolled to a ball it is a closed
 * body, flat it is a sheet. POSITION, NORMAL, TEXCOORD_0, then the indices. */
Bytes grid(int side, bool ball) {
    const double PI = 3.14159265358979323846;
    std::vector<float> pos, nrm, uv;
    std::vector<uint32_t> idx;
    for (int y = 0; y <= side; ++y)
        for (int x = 0; x <= side; ++x) {
            const double u = (double)x / side, v = (double)y / side, a = (x % side) * 2 * PI / side, h = v * PI;
            const double s = y == 0 || y == side ? 0 : std::sin(h);
            const float n[3] = { (float)(s * std::cos(a)), (float)std::cos(h), (float)(-s * std::sin(a)) };
            for (int k = 0; k < 3; ++k) nrm.push_back(ball ? n[k] : k == 1 ? 1.0f : 0.0f);
            if (ball) for (const float c : n) pos.push_back(c * 0.5f);
            else pos.insert(pos.end(), { (float)u - 0.5f, 0, (float)v - 0.5f });
            uv.insert(uv.end(), { (float)u, (float)v });
        }
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            const uint32_t a = (uint32_t)(y * (side + 1) + x), b = a + 1, c = a + (uint32_t)side + 1, d = c + 1;
            if (!ball || y > 0) idx.insert(idx.end(), { a, c, b });
            if (!ball || y + 1 < side) idx.insert(idx.end(), { b, c, d });
        }
    Bytes out;
    const auto add = [&](const void *data, size_t bytes) {
        out.insert(out.end(), (const uint8_t *)data, (const uint8_t *)data + bytes);
    };
    add(pos.data(), pos.size() * 4);
    add(nrm.data(), nrm.size() * 4);
    add(uv.data(), uv.size() * 4);
    add(idx.data(), idx.size() * 4);
    return out;
}

std::string number(size_t v) { return std::to_string(v); }

/* `nodes` are the nodes of the scene, each a grid; `material` is its JSON. */
std::string gltf(const std::string &id, int side, bool ball, const std::string &nodes, size_t node_count, const std::string &material) {
    const size_t points = (size_t)(side + 1) * (side + 1), corners = (size_t)side * (ball ? side - 1 : side) * 6;
    const size_t offsets[] = { 0, points * 12, points * 24, points * 32 }, sizes[] = { points * 12, points * 12, points * 8, corners * 4 };
    const char *types[] = { "VEC3", "VEC3", "VEC2", "SCALAR" };
    std::string views, accessors, roots;
    for (int i = 0; i < 4; ++i) {
        const std::string comma = i ? "," : "";
        views += comma + "{\"buffer\":0,\"byteOffset\":" + number(offsets[i]) + ",\"byteLength\":" + number(sizes[i]) + "}";
        accessors += comma + "{\"bufferView\":" + number((size_t)i) + ",\"componentType\":" + (i == 3 ? "5125" : "5126") +
                     ",\"count\":" + number(i == 3 ? corners : points) + ",\"type\":\"" + types[i] + "\"}";
    }
    for (size_t i = 0; i < node_count; ++i) roots += (i ? "," : "") + number(i);
    return "{\"scenes\":[{\"nodes\":[" + roots + "]}],\"nodes\":[" + nodes + "],\"meshes\":[{\"primitives\":[{\"attributes\":"
           "{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2},\"indices\":3,\"material\":0}]}],\"materials\":[" + material +
           "],\"textures\":[{\"source\":0},{\"source\":1}],\"images\":[{\"uri\":\"textures/" + id + "_diff_2k.jpg\"},{\"uri\":\"textures/" +
           id + "_nor_gl_2k.jpg\"}],\"buffers\":[{\"uri\":\"" + id + ".bin\",\"byteLength\":" + number(offsets[3] + sizes[3]) +
           "}],\"bufferViews\":[" + views + "],\"accessors\":[" + accessors + "]}";
}

const char *PLAIN = "{\"name\":\"stone\",\"normalTexture\":{\"index\":1},\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"baseColorTexture\":{\"index\":0}}}";
const char *CUT_OUT = "{\"name\":\"leaf\",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.4,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"baseColorTexture\":{\"index\":0}}}";

std::string entry(Net &net, const std::string &file, const Bytes &bytes) {
    net.pages[DL + file] = bytes;
    return "{\"url\":\"" + DL + file + "\",\"size\":" + number(bytes.size());
}

void add_model(Net &net, const std::string &id, const std::string &scene, const Bytes &triangles, bool opacity) {
    net.text(API + "info/" + id, "{\"type\":2,\"name\":\"Test Thing\",\"authors\":{\"Ann\":\"All\"},\"dimensions\":[1000,1000,1000]}");
    const std::string color = id + "_diff_2k.jpg", normal = id + "_nor_gl_2k.jpg";
    std::string files = "{\"gltf\":{\"2k\":{\"gltf\":" + entry(net, id + ".gltf", Bytes(scene.begin(), scene.end())) + ",\"include\":{\"" +
                        id + ".bin\":" + entry(net, id + ".bin", triangles) + "},\"textures/" + color + "\":" +
                        entry(net, color, flat(90, 80, 70)) + "},\"textures/" + normal + "\":" + entry(net, normal, flat(128, 128, 255)) + "}}}}}";
    if (opacity) files += ",\"Alpha\":{\"2k\":{\"jpg\":" + entry(net, id + "_alpha_2k.jpg", leaf_opacity()) + "}}}";
    net.text(API + "files/" + id, files + "}");
}

daiasset::Order order(const std::string &id, size_t triangles) {
    daiasset::Order o;
    o.source = "polyhaven";
    o.id = id;
    o.triangles = triangles;
    return o;
}

bool install(const Net &net, const daiasset::Order &o, daiasset::Installed *done, std::string *why) {
    *done = daiasset::Installed();
    why->clear();
    return daiasset::install(PROJECT, o, net.fetch(), done, why);
}

/* The JSON and the meshes of a .glb. */
struct Glb {
    Bytes file;
    daijson::Document doc;
    std::vector<dai_mesh_data> meshes;

    explicit Glb(const std::string &path) {
        daifile::read(path.c_str(), &file);
        uint32_t length = 0;
        if (file.size() > 20) std::memcpy(&length, &file[12], 4);
        std::string error;
        doc.parse(length ? (const char *)&file[20] : "{}", length ? length : 2, &error);
        meshes.resize(dai_gltf_read_geometry(file.data(), file.size(), nullptr, 0, nullptr, 0));
        dai_gltf_read_geometry(file.data(), file.size(), meshes.data(), (uint32_t)meshes.size(), nullptr, 0);
    }
    ~Glb() { dai_gltf_free_geometry(meshes.data(), (uint32_t)meshes.size()); }
    std::string json() const { uint32_t n; std::memcpy(&n, &file[12], 4); return std::string((const char *)&file[20], n); }
};

const std::string LIBRARY = PROJECT + "/assets/library/polyhaven/";

void test_a_body_with_levels() {
    Net net;
    add_model(net, "rock", gltf("rock", 64, true, "{\"name\":\"rock\",\"mesh\":0,\"scale\":[2,2,2],\"translation\":[0,1,0]}", 1, PLAIN),
              grid(64, true), false);
    daiasset::Installed done;
    std::string why;
    CHECK(install(net, order("rock", 5000), &done, &why), "a model installs: %s", why.c_str());
    if (done.models.size() != 1) { CHECK(false, "one thing became %zu files", done.models.size()); return; }
    const daiasset::ModelReport &report = done.models[0];
    CHECK(report.file == "rock.glb" && std::fabs(report.size_m[1] - 2) < 0.05, "the node's scale is lost: %g m", report.size_m[1]);
    CHECK(report.triangles.size() >= 3 && report.triangles[0] <= 5100 && report.triangles[0] > 4000,
          "%zu levels, the finest with %zu triangles", report.triangles.size(), report.triangles[0]);
    for (size_t i = 1; i < report.triangles.size(); ++i)
        CHECK(report.triangles[i] * 2 < report.triangles[i - 1], "level %zu is hardly coarser", i);

    const Glb glb(LIBRARY + "rock/rock.glb");
    CHECK(glb.json().find("MSFT_lod") != std::string::npos && glb.meshes.size() == 1, "the levels are not inside the file");
    CHECK(glb.json().find("occlusionTexture") == std::string::npos, "occlusion out of nowhere");
    float low = 1e9f;
    for (uint32_t i = 0; !glb.meshes.empty() && i < glb.meshes[0].vertex_count; ++i) low = std::fmin(low, glb.meshes[0].vertices[i].position.y);
    CHECK(std::fabs(low) < 0.02f, "the node's place is lost: lowest point at %g", low);

    daiasset::Licences licences(PROJECT);
    const daiasset::Entry *listed = licences.load(&why) ? licences.find("polyhaven", "rock") : nullptr;
    CHECK(listed && listed->kind == daiasset::Kind::MODEL && listed->licence == "CC0-1.0" && listed->authors == "Ann", "the licence is not listed");
    if (!listed) return;
    CHECK(daiasset::order_of(*listed).triangles == 5000 && licences.missing(*listed).empty(), "the entry does not say how to fetch it again");
}

void test_leaves_are_cut_out_and_have_two_sides() {
    Net net;
    const std::string nodes = "{\"name\":\"fern_a_LOD0\",\"mesh\":0},{\"name\":\"fern_b_LOD0\",\"mesh\":0,\"translation\":[3,0,0]},"
                              "{\"name\":\"fern_b_LOD1\",\"mesh\":0,\"translation\":[3,0,0]}";
    add_model(net, "fern", gltf("fern", 4, false, nodes, 3, CUT_OUT), grid(4, false), true);
    daiasset::Installed done;
    std::string why;
    CHECK(install(net, order("fern", 1000), &done, &why), "a collection installs: %s", why.c_str());
    if (done.models.size() != 2) { CHECK(false, "two ferns became %zu files", done.models.size()); return; }
    CHECK(done.models[0].file == "fern_a.glb" && done.models[1].file == "fern_b.glb", "named %s", done.models[1].file.c_str());
    const Glb glb(LIBRARY + "fern/fern_b.glb");
    if (glb.meshes.size() != 1) { CHECK(false, "%zu meshes", glb.meshes.size()); return; }
    const dai_mesh_data &mesh = glb.meshes[0];
    CHECK(mesh.index_count == 4 * 4 * 6 * 2, "a leaf has %u corners instead of two sides", mesh.index_count);
    float far = 0, up = 0;
    for (uint32_t i = 0; i < mesh.vertex_count; ++i) {
        far = std::fmax(far, std::fabs(mesh.vertices[i].position.x));
        up += mesh.vertices[i].normal.y;
    }
    CHECK(far < 0.51f, "a piece kept its place in the row: reaches to %g", far);
    CHECK(std::fabs(up) < 1e-3f, "the back does not look the other way");
    CHECK(glb.json().find("\"alphaMode\":\"MASK\",\"alphaCutoff\":0.4") != std::string::npos, "the leaf is not cut out");

    const daijson::Value *view = glb.doc.root()->get("bufferViews");
    const int image = glb.doc.root()->get("images")->at(0)->int_at("bufferView", -1);
    const daijson::Value *place = view->at((size_t)image);
    uint32_t json_length;
    std::memcpy(&json_length, &glb.file[12], 4);
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    daiimg::read_png(&glb.file[28 + json_length + (size_t)place->num_at("byteOffset", 0)], (size_t)place->num_at("byteLength", 0),
                     rgba, &w, &h, nullptr, 0);
    CHECK(w == EDGE && rgba[3] == 0 && rgba[(16 * EDGE + 16) * 4 + 3] == 255 && rgba[0] == 90, "the opacity did not get into the picture");
}

void test_damaged_models_are_refused() {
    Net net;
    daiasset::Installed done;
    std::string why;
    const auto refused = [&](const std::string &id, const char *reason) {
        const bool ok = install(net, order(id, 1000), &done, &why);
        CHECK(!ok && why.find(reason) != std::string::npos && !fs::exists(LIBRARY + id), "%s, wanted \"%s\": %s", id.c_str(), reason, why.c_str());
    };
    const std::string node = "{\"name\":\"x\",\"mesh\":0}";
    Bytes half = grid(4, false);
    half.resize(half.size() / 2);
    add_model(net, "cut", gltf("cut", 4, false, node, 1, PLAIN), half, false);
    refused("cut", "bufferView");
    std::string greedy = gltf("greedy", 4, false, node, 1, PLAIN);
    greedy.replace(greedy.find("\"count\":25"), 10, "\"count\":99999999");
    add_model(net, "greedy", greedy, grid(4, false), false);
    refused("greedy", "reaches past its data");
    add_model(net, "loop", gltf("loop", 4, false, "{\"name\":\"x\",\"children\":[0]}", 1, PLAIN), grid(4, false), false);
    refused("loop", "node tree");
    add_model(net, "bare", gltf("other", 4, false, node, 1, PLAIN), grid(4, false), false);
    refused("bare", "did not come along");
}

void test_search() {
    Net net;
    net.text(API + "assets?type=models", "{\"fern_02\":{\"name\":\"Fern\",\"download_count\":5},\"old_chair\":{\"name\":\"Chair\"}}");
    std::vector<daiasset::Hit> hits;
    std::string why;
    const daiasset::Source *source = daiasset::find_source("polyhaven");
    CHECK(source->search(daiasset::Kind::MODEL, "chair", 5, net.fetch(), &hits, &why) && hits.size() == 1 && hits[0].id == "old_chair",
          "models are searched in their own list");
    CHECK(daiasset::offers(*source, daiasset::Kind::MODEL) && !daiasset::offers(*daiasset::find_source("ambientcg"), daiasset::Kind::MODEL),
          "who offers models");
}

} // namespace

int main() {
    fs::remove_all(PROJECT);
    test_a_body_with_levels();
    test_leaves_are_cut_out_and_have_two_sides();
    test_damaged_models_are_refused();
    test_search();
    fs::remove_all(PROJECT);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
