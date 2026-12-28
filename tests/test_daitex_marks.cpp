// Marks: what they cover, how their words stand, and that the cover reaches the file.
#include "daitex/bake.hpp"
#include "daitex/library.hpp"
#include "daitex/maps.hpp"
#include "dai_png.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace {

int g_pass = 0, g_fail = 0;

void check(bool ok, const char *what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::printf("  FAIL %s\n", what);
}

daitex::Graph graph_of(const std::string &node, const std::string &folder = "") {
    const std::string text = "{\"daitex\":1,\"resolution\":128,\"nodes\":[" + node + "],\"out\":{\"opacity\":\"n\"}}";
    daitex::Graph g;
    std::string error;
    if (!daitex::parse(text.c_str(), text.size(), folder, &g, &error)) std::printf("  %s\n", error.c_str());
    return g;
}

int alpha_at(const daitex::Bake &b, float u, float v) {
    return b.base_color[((size_t)(v * b.size) * b.size + (size_t)(u * b.size)) * 4 + 3];
}

/* Share of the box that is covered. */
float covered(const daitex::Bake &b, float u0, float v0, float u1, float v1) {
    double sum = 0;
    int count = 0;
    for (float v = v0; v < v1; v += 1.0f / b.size)
        for (float u = u0; u < u1; u += 1.0f / b.size, ++count) sum += alpha_at(b, u, v) / 255.0;
    return count ? (float)(sum / count) : 0.0f;
}

daitex::Bake baked(const daitex::Graph &g) {
    daitex::Bake b;
    daitex::bake(g, &b);
    return b;
}

void test_patch() {
    std::printf("[1] a patch covers its shape and nothing else\n");
    const daitex::Bake box = baked(graph_of(R"({"id":"n","type":"patch","params":{"y":0.3,"width":0.4,"height":0.2}})"));
    check(alpha_at(box, 0.5f, 0.3f) == 255 && alpha_at(box, 0.5f, 0.7f) == 0, "y counts from the top");
    check(alpha_at(box, 0.35f, 0.3f) == 255 && alpha_at(box, 0.25f, 0.3f) == 0, "as wide as it says");
    const daitex::Bake sign = baked(graph_of(R"({"id":"n","type":"patch","kind":"triangle"})"));
    check(alpha_at(sign, 0.2f, 0.85f) == 255 && alpha_at(sign, 0.2f, 0.2f) == 0, "a triangle stands on its base");
}

void test_runs() {
    std::printf("[2] runs hang from one height and get fewer further down\n");
    const daitex::Bake b = baked(graph_of(
        R"({"id":"r","type":"runs","params":{"top":0.2,"length":0.7}},{"id":"n","type":"levels","in":"r.depth","params":{"in_max":0.1}})"));
    check(covered(b, 0, 0, 1, 0.1f) == 0.0f, "nothing above their start");
    check(covered(b, 0, 0.25f, 1, 0.35f) > 1.5f * covered(b, 0, 0.75f, 1, 0.85f), "the short ones end early");
    check(covered(b, 0, 0.93f, 1, 1) == 0.0f, "none is longer than the longest");
}

void test_text() {
    std::printf("[3] words stand upright in the middle\n");
    const std::string font = R"("font":"Righteous-Regular.ttf","params":{"height":0.4}})", fonts = "examples/models/fonts";
    const daitex::Graph g = graph_of(R"({"id":"n","type":"text","text":"L",)" + font, fonts);
    check(g.files.size() == 1, "the font is one of the graph's files");
    const daitex::Bake b = baked(g);
    check(covered(b, 0.3f, 0.6f, 0.7f, 0.72f) > 2.0f * covered(b, 0.3f, 0.3f, 0.7f, 0.42f), "the foot of the L is at the bottom");
    check(covered(b, 0, 0, 1, 0.27f) == 0.0f && covered(b, 0, 0.73f, 1, 1) == 0.0f, "as high as it says");
    const daitex::Bake two = baked(graph_of(R"({"id":"n","type":"text","text":"H\nH","font":"Righteous-Regular.ttf","params":{"height":0.2}})", fonts));
    check(alpha_at(two, 0.5f, 0.5f) == 0 && covered(two, 0.4f, 0.2f, 0.6f, 0.45f) > 0.1f && covered(two, 0.4f, 0.55f, 0.6f, 0.8f) > 0.1f,
          "a new line starts another row");
    daitex::Graph none;
    std::string error;
    check(!daitex::parse(R"({"daitex":1,"nodes":[{"id":"n","type":"text","text":"L"}],"out":{"opacity":"n"}})", &none, &error) &&
          error.find("font") != std::string::npos, "words without a font are refused with a reason");
}

void test_files() {
    std::printf("[4] the cover reaches the file, and only then\n");
    char folder[] = "/tmp/daitex-marks-XXXXXX";
    if (!mkdtemp(folder)) return check(false, "a folder to write in");
    for (const char *name : { "blood", "rust" }) {
        daitex::Graph g;
        std::string error;
        check(daitex::load_reference(name, "", &g, &error), name);
        g.resolution = 64;
        const std::string path = std::string(folder) + "/" + name + ".daitex";
        daitex::MapsResult result;
        check(daitex::update_maps(g, path, &result, &error) && result.baked, "baked");
        check(daitex::update_maps(g, path, &result, &error) && !result.baked, "not baked twice");
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        check(daiimg::read_png_file(daitex::map_path(path, "_basecolor.png").c_str(), px, &w, &h, nullptr, 0), "read back");
        size_t clear = 0;
        for (size_t i = 3; i < px.size(); i += 4) clear += px[i] < 8;
        check(std::string(name) == "blood" ? clear > px.size() / 16 : clear == 0, "clear where the mark is not");
        for (const std::string &map : daitex::map_paths(g, path)) std::remove(map.c_str());
    }
    rmdir(folder);
}

} // namespace

int main() {
    test_patch();
    test_runs();
    test_text();
    test_files();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
