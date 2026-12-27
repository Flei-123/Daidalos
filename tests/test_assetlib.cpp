// The asset library import: sources, surfaces, skies, licences. The net is a
// table of answers in here, so it runs without one.
//
//   ./build/test_assetlib

#include "assetlib/install.hpp"
#include "assetlib/licences.hpp"
#include "dai_file.hpp"
#include "dai_hdr.hpp"
#include "dai_material.h"
#include "dai_png.hpp"
#include "dai_zip.hpp"
#include "daitex/graph.hpp"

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

const std::string PROJECT = "build/assetlib_test";
const std::string PH = "https://api.polyhaven.com/", DL = "https://dl.polyhaven.org/", ACG = "https://ambientcg.com/";
const uint32_t EDGE = 512;
const double PI = 3.14159265358979323846, TILE = 2.0, RELIEF = 0.03;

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

template <class Pixel> Bytes picture(Pixel pixel) {
    Bytes rgba((size_t)EDGE * EDGE * 4, 255);
    for (uint32_t y = 0; y < EDGE; ++y)
        for (uint32_t x = 0; x < EDGE; ++x) pixel(x, y, &rgba[((size_t)y * EDGE + x) * 4]);
    return daiimg::encode_png_rgb(rgba.data(), EDGE, EDGE);
}

Bytes flat(int r, int g, int b) {
    return picture([=](uint32_t, uint32_t, uint8_t *px) { px[0] = (uint8_t)r; px[1] = (uint8_t)g; px[2] = (uint8_t)b; });
}

uint8_t byte(double v) { return (uint8_t)std::lround(std::min(1.0, std::max(0.0, v)) * 255); }

// Waves RELIEF deep on a tile TILE wide, and the normal map that belongs to them.
Bytes wave_height() {
    return picture([](uint32_t x, uint32_t y, uint8_t *px) {
        const double u = (x + 0.5) / EDGE, v = (y + 0.5) / EDGE;
        px[0] = px[1] = px[2] = byte(0.5 + 0.25 * std::sin(6 * PI * u) + 0.25 * std::sin(4 * PI * v));
    });
}
Bytes wave_normal() {
    return picture([](uint32_t x, uint32_t y, uint8_t *px) {
        const double u = (x + 0.5) / EDGE, v = (y + 0.5) / EDGE;
        const double du = 0.25 * 6 * PI * std::cos(6 * PI * u) * RELIEF / TILE;
        const double dv = 0.25 * 4 * PI * std::cos(4 * PI * v) * RELIEF / TILE;
        const double length = std::sqrt(du * du + dv * dv + 1);
        px[0] = byte(0.5 - 0.5 * du / length); px[1] = byte(0.5 + 0.5 * dv / length); px[2] = byte(0.5 + 0.5 / length);
    });
}

void add_polyhaven(Net &net, const std::string &id, const std::map<std::string, Bytes> &maps) {
    net.text(PH + "info/" + id, "{\"type\":1,\"name\":\"Test Road\",\"authors\":{\"Ann\":\"All\"},\"dimensions\":[2000,2000]}");
    std::string files = "{";
    for (const auto &map : maps) {
        const std::string url = DL + id + "_" + map.first + ".jpg";
        files += (files.size() > 1 ? "," : "") + ("\"" + map.first) + "\":{\"2k\":{\"jpg\":{\"url\":\"" + url +
                 "\",\"size\":" + std::to_string(map.second.size()) + "}}}";
        net.pages[url] = map.second;
    }
    net.text(PH + "files/" + id, files + "}");
}

void add_ambientcg(Net &net, const std::string &id, const std::vector<daizip::Member> &members) {
    const std::string link = ACG + "get?file=" + id + "_2K-JPG.zip";
    net.text(ACG + "api/v2/full_json?type=Material&include=downloadData,dimensionsData&id=" + id,
             "{\"foundAssets\":[{\"assetId\":\"" + id + "\",\"displayName\":\"Test Paper\",\"dimensionX\":0,"
             "\"downloadFolders\":{\"default\":{\"downloadFiletypeCategories\":{\"zip\":{\"downloads\":["
             "{\"attribute\":\"2K-JPG\",\"downloadLink\":\"" + link + "\"}]}}}}}]}");
    net.text(link, daizip::build(members));
}

std::string text_of(const Bytes &bytes) { return std::string(bytes.begin(), bytes.end()); }

daiasset::Order order(const std::string &source, const std::string &id) {
    daiasset::Order o;
    o.source = source;
    o.id = id;
    return o;
}

bool install(const Net &net, const daiasset::Order &o, daiasset::Installed *done, std::string *why) {
    *done = daiasset::Installed();
    why->clear();
    return daiasset::install(PROJECT, o, net.fetch(), done, why);
}

void test_polyhaven_surface() {
    Net net;
    add_polyhaven(net, "road", { { "Diffuse", flat(90, 90, 90) }, { "nor_gl", wave_normal() },
                                 { "arm", flat(255, 200, 0) }, { "AO", flat(0, 0, 0) }, { "Displacement", wave_height() } });
    daiasset::Order o = order("polyhaven", "road");
    o.graph = true;
    daiasset::Installed done;
    std::string why;
    CHECK(install(net, o, &done, &why), "a surface installs: %s", why.c_str());
    CHECK(done.entry.licence == "CC0-1.0" && done.entry.authors == "Ann" && done.entry.tile_m == 2.0,
          "licence, author and size come along: %s %s %g", done.entry.licence.c_str(), done.entry.authors.c_str(), done.entry.tile_m);
    CHECK(std::fabs(done.entry.relief_m / RELIEF - 1) < 0.05, "the depth follows from the normal map: %g", done.entry.relief_m);

    const std::string folder = PROJECT + "/assets/library/polyhaven/road/";
    dai_matfile m;
    CHECK(dai_matfile_load(&m, (folder + "road.daimat").c_str(), nullptr, 0) == DAI_OK, "the material loads");
    CHECK(std::string(m.base_color_map) == "library/polyhaven/road/color.png" && m.triplanar == 1 && m.triplanar_scale == 2.0f,
          "it wears the colour at its size: %s %g", m.base_color_map, m.triplanar_scale);
    CHECK(fs::exists(folder + "orm.png") && !fs::exists(folder + "occlusion.png"), "the packed map wins over single ones");

    daitex::Graph graph;
    CHECK(daitex::parse_file((folder + "road.daitex").c_str(), &graph, &why), "the graph loads: %s", why.c_str());
    CHECK(graph.warnings.empty(), "without a warning: %s", graph.warnings.empty() ? "" : graph.warnings[0].c_str());
    CHECK(graph.roughness.is_node && graph.roughness.input.channel == 1 && graph.height.is_node, "and reads roughness from green");
}

void test_ambientcg_surface() {
    Net net;
    add_ambientcg(net, "Paper1", { { "../../../../evil_Color.jpg", text_of(flat(200, 180, 160)) },
                                   { "Paper1_NormalGL.jpg", text_of(flat(128, 128, 255)) },
                                   { "Paper1_NormalDX.jpg", "not looked at" },
                                   { "Paper1_Roughness.jpg", text_of(flat(170, 170, 170)) } });
    daiasset::Installed done;
    std::string why;
    CHECK(install(net, order("ambientcg", "Paper1"), &done, &why), "a zipped surface installs: %s", why.c_str());
    CHECK(done.entry.tile_m > 0 && done.warnings.size() == 1, "an unknown size is a guess, and says so");
    const std::string folder = PROJECT + "/assets/library/ambientcg/Paper1/";
    CHECK(fs::exists(folder + "color.png") && !fs::exists(PROJECT + "/../evil_Color.jpg"), "names in the zip choose no path");
    Bytes orm;
    uint32_t w = 0, h = 0;
    daiimg::read_png_file((folder + "orm.png").c_str(), orm, &w, &h, nullptr, 0);
    CHECK(orm.size() > 4 && orm[0] == 255 && orm[1] == 170 && orm[2] == 0, "single maps are packed, missing ones neutral");
}

void test_refusals() {
    Net net;
    daiasset::Installed done;
    std::string why;
    const auto refused = [&](const daiasset::Order &o, const char *reason) {
        const bool ok = install(net, o, &done, &why);
        CHECK(!ok && why.find(reason) != std::string::npos, "refused with \"%s\": %s", reason, why.c_str());
    };
    refused(order("nowhere", "road"), "no source");
    refused(order("polyhaven", "../road"), "not an asset id");
    refused(order("polyhaven", "unknown"), "404");

    add_polyhaven(net, "bent", { { "Diffuse", flat(1, 2, 3) } });
    std::string files = text_of(net.pages[PH + "files/bent"]);
    net.text(PH + "files/bent", std::string(files).replace(files.find(DL), DL.size(), "https://example.org/"));
    refused(order("polyhaven", "bent"), "points elsewhere");
    add_polyhaven(net, "short", { { "Diffuse", flat(1, 2, 3) } });
    net.pages[DL + "short_Diffuse.jpg"].pop_back();
    refused(order("polyhaven", "short"), "incomplete");
    add_polyhaven(net, "text", { { "Diffuse", Bytes(100, 'x') } });
    refused(order("polyhaven", "text"), "not a usable picture");
    add_ambientcg(net, "Bare", { { "Bare_Roughness.jpg", text_of(flat(1, 1, 1)) } });
    refused(order("ambientcg", "Bare"), "no colour map");

    fs::create_directories(PROJECT + "/assets/library/polyhaven/mine");
    add_polyhaven(net, "mine", { { "Diffuse", flat(1, 2, 3) } });
    refused(order("polyhaven", "mine"), "no licence is known");
}

void test_licences() {
    daiasset::Licences licences(PROJECT);
    std::string why;
    CHECK(licences.load(&why) && licences.entries().size() == 2, "both assets are listed: %s", why.c_str());
    CHECK(licences.unlisted() == std::vector<std::string>{ "library/polyhaven/mine" }, "a folder without a licence is found");
    const daiasset::Entry *road = licences.find("polyhaven", "road");
    CHECK(road && licences.missing(*road).empty(), "nothing is missing");
    if (!road) return;
    fs::remove(PROJECT + "/assets/library/polyhaven/road/normal.png");
    CHECK(licences.missing(*road) == std::vector<std::string>{ "normal.png" }, "until a file is gone");
    const daiasset::Order again = daiasset::order_of(*road);
    CHECK(again.graph && again.resolution_k == 2 && again.tile_m == 2.0 && std::fabs(again.relief_m - road->relief_m) < 1e-6,
          "the entry holds all it takes to fetch it again");

    Net net;
    add_polyhaven(net, "road", { { "Diffuse", flat(90, 90, 90) } });
    daiasset::Installed done;
    CHECK(install(net, order("polyhaven", "road"), &done, &why) && !fs::exists(PROJECT + "/assets/library/polyhaven/road/road.daitex"),
          "a second import replaces the files of the first: %s", why.c_str());

    const std::string escape = "{\"assets\":[{\"source\":\"polyhaven\",\"id\":\"../../x\",\"kind\":\"surface\",\"files\":[]}]}";
    daifile::write(licences.path().c_str(), escape.data(), escape.size());
    CHECK(!licences.load(&why), "a list that leaves the library is refused");
}

// A grey sky with one small bright spot, plain pixels or run length encoded.
Bytes sky_file(uint32_t w, uint32_t h, uint32_t sun_x, uint32_t sun_y, bool packed) {
    const std::string header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(h) + " +X " + std::to_string(w) + "\n";
    Bytes file(header.begin(), header.end());
    const auto pixel = [&](uint32_t x, uint32_t y, int c) -> uint8_t {
        const bool sun = x / 2 == sun_x / 2 && y / 2 == sun_y / 2;
        return c < 3 ? 128 : sun ? 140 : y < h / 2 ? 129 : 127;      /* 2^11, 1 and 1/4 */
    };
    for (uint32_t y = 0; y < h; ++y) {
        if (packed) for (const uint32_t b : { 2u, 2u, w >> 8, w & 255 }) file.push_back((uint8_t)b);
        for (int c = 0; packed && c < 4; ++c)
            for (uint32_t x = 0, run; x < w; x += run) {
                for (run = 1; run < 127 && x + run < w && pixel(x + run, y, c) == pixel(x, y, c);) ++run;
                file.push_back((uint8_t)(128 + run));
                file.push_back(pixel(x, y, c));
            }
        for (uint32_t x = 0; !packed && x < w; ++x) for (int c = 0; c < 4; ++c) file.push_back(pixel(x, y, c));
    }
    return file;
}

void test_sky() {
    std::string why;
    daiimg::HdrPicture plain, packed;
    const Bytes file = sky_file(256, 128, 192, 32, true), raw = sky_file(256, 128, 192, 32, false);
    CHECK(daiimg::read_hdr(raw.data(), raw.size(), &plain, &why) && daiimg::read_hdr(file.data(), file.size(), &packed, &why),
          "both ways to write a row are read: %s", why.c_str());
    CHECK(plain.rgb == packed.rgb && plain.rgb[0] == 1.0f && plain.rgb.back() == 0.25f, "and give the same light");
    const daiimg::SkyLight light = daiimg::measure_sky(packed);
    /* u 0.75, v 0.25: to the right, half way up */
    CHECK(light.has_sun && std::fabs(light.sun_direction.x - 0.707) < 0.02 && std::fabs(light.sun_direction.y - 0.707) < 0.02 &&
              std::fabs(light.sun_direction.z) < 0.02,
          "the sun stands where it shines: %g %g %g", light.sun_direction.x, light.sun_direction.y, light.sun_direction.z);
    CHECK(std::fabs(light.sky_color.x - 1) < 0.01 && std::fabs(light.ground_color.x - 0.25) < 0.01, "sky and ground are apart");
    for (size_t cut : { file.size() / 2, size_t(30), size_t(0) }) {
        daiimg::HdrPicture out;
        CHECK(!daiimg::read_hdr(file.data(), cut, &out, &why), "a sky cut at %zu is refused", cut);
    }
    for (float &v : plain.rgb) v = 1;
    CHECK(!daiimg::measure_sky(plain).has_sun, "an even sky has no sun");

    Net net;
    net.text(PH + "info/dusk", "{\"type\":0,\"name\":\"Dusk\",\"authors\":{\"Ann\":\"All\"}}");
    net.text(PH + "files/dusk", "{\"hdri\":{\"2k\":{\"hdr\":{\"url\":\"" + DL + "dusk.hdr\",\"size\":" + std::to_string(file.size()) + "}}}}");
    net.pages[DL + "dusk.hdr"] = file;
    daiasset::Installed done;
    CHECK(install(net, order("polyhaven", "dusk"), &done, &why) && done.light.has_sun &&
              fs::exists(PROJECT + "/assets/library/polyhaven/dusk/dusk.hdr"),
          "a sky installs with its light: %s", why.c_str());
}

void test_zip() {
    std::vector<daizip::Entry> entries;
    std::string why;
    std::string zip = daizip::build({ { "a.txt", "hello" }, { "b.txt", "" } });
    const auto read = [&] { return daizip::read((const uint8_t *)zip.data(), zip.size(), &entries, &why); };
    CHECK(read() && entries.size() == 2 && std::string((const char *)entries[0].data, entries[0].size) == "hello", "an archive reads back");
    zip[zip.find("hello")] = 'j';
    CHECK(!read() && why.find("a.txt") != std::string::npos, "damage is noticed: %s", why.c_str());
    zip.resize(zip.size() / 2);
    CHECK(!read(), "half an archive is none");
}

void test_search() {
    Net net;
    net.text(PH + "assets?type=textures", "{\"wet_road\":{\"name\":\"Wet Road\",\"tags\":[\"asphalt\"],\"download_count\":5},"
             "\"dry_road\":{\"name\":\"Dry Road\",\"categories\":[\"asphalt\"],\"download_count\":9},\"oak\":{\"name\":\"Oak\"}}");
    std::vector<daiasset::Hit> hits;
    std::string why;
    const daiasset::Source *source = daiasset::find_source("polyhaven");
    CHECK(source && source->search(daiasset::Kind::SURFACE, "Asphalt road", 10, net.fetch(), &hits, &why) && hits.size() == 2 &&
              hits[0].id == "dry_road", "every word counts, the popular one first: %zu %s", hits.size(), why.c_str());
}

const std::string FSD = "https://huggingface.co/datasets/Fhrozen/FSD50k/resolve/ccf1acaff12f3f4a4c10052dddafbb6d22152c9b/";

void test_fsd50k() {
    Net net;
    const std::string cc0 = "\"license\":\"http://creativecommons.org/publicdomain/zero/1.0/\",\"uploader\":\"ann\"";
    net.text(FSD + "metadata/dev_clips_info_FSD50K.json",
             "{\"11\":{\"title\":\"Room tone\",\"description\":\"a chain rattles\",\"tags\":[]," + cc0 + "},"
             "\"12\":{\"title\":\"Winch\",\"description\":\"\",\"tags\":[\"Chain\"]," + cc0 + "},"
             "\"13\":{\"title\":\"Chain by\",\"tags\":[],\"license\":\"http://creativecommons.org/licenses/by/3.0/\"}}");
    net.text(FSD + "metadata/eval_clips_info_FSD50K.json", "{}");
    net.text(FSD + "clips/dev/12.wav", "RIFF clip");

    const daiasset::Source *source = daiasset::find_source("fsd50k");
    std::vector<daiasset::Hit> hits;
    std::string why;
    CHECK(source && daiasset::offers(*source, daiasset::Kind::SOUND) && !daiasset::offers(*source, daiasset::Kind::SURFACE),
          "a source of sounds offers nothing else");
    CHECK(source && source->search(daiasset::Kind::SOUND, "chain", 10, net.fetch(), &hits, &why) && hits.size() == 2 &&
              hits[0].id == "12" && hits[1].id == "11",
          "only CC0 clips, a tag before a description: %zu %s", hits.size(), why.c_str());

    daiasset::Installed done;
    CHECK(install(net, order("fsd50k", "12"), &done, &why), "a sound installs: %s", why.c_str());
    CHECK(done.entry.authors == "ann" && done.entry.licence == "CC0-1.0" && done.entry.kind == daiasset::Kind::SOUND,
          "with author and licence: %s %s", done.entry.authors.c_str(), done.entry.licence.c_str());
    CHECK(fs::exists(PROJECT + "/assets/library/fsd50k/12/12.wav"), "the clip is in the project");
    daiasset::Licences licences(PROJECT);
    CHECK(licences.load(&why) && licences.find("fsd50k", "12"), "and in the list: %s", why.c_str());
    CHECK(!install(net, order("fsd50k", "13"), &done, &why) && why.find("not CC0") != std::string::npos,
          "another licence is refused: %s", why.c_str());
}

} // namespace

int main() {
    fs::remove_all(PROJECT);
    fs::create_directories(PROJECT + "/assets");
    test_zip();
    test_polyhaven_surface();
    test_ambientcg_surface();
    test_refusals();
    test_licences();
    fs::remove_all(PROJECT);
    fs::create_directories(PROJECT + "/assets");
    test_sky();
    test_search();
    test_fsd50k();
    fs::remove_all(PROJECT);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
