#include "surface.hpp"

#include "answer.hpp"

#include "../dai_png.hpp"
#include "../gputex/picture.hpp"

#include <algorithm>
#include <cmath>

namespace daiasset {

namespace {

using gputex::Picture;

/* Relief is measured on a grid this fine: pictures are noisy pixel by pixel. */
const int GRID = 256;
/* Below this the height map and the normal map do not show the same surface. */
const double MIN_CORRELATION = 0.3;

const struct { Role role; const char *name; } NAMES[] = {
    { Role::COLOR, "color" },         { Role::NORMAL, "normal" },     { Role::ORM, "orm" },
    { Role::OCCLUSION, "occlusion" }, { Role::ROUGHNESS, "roughness" }, { Role::METALLIC, "metallic" },
    { Role::HEIGHT, "height" },
};

const char *name_of(Role role) {
    for (const auto &n : NAMES) if (n.role == role) return n.name;
    return "";
}

/* The channel of the packed map a single one goes to, or -1. */
int channel_of(Role role) {
    return role == Role::OCCLUSION ? 0 : role == Role::ROUGHNESS ? 1 : role == Role::METALLIC ? 2 : -1;
}

struct Decoded { Role role; Picture picture; };

const Picture *find(const std::vector<Decoded> &all, Role role) {
    for (const Decoded &d : all) if (d.role == role) return &d.picture;
    return nullptr;
}

const char *extension_of(const Bytes &file) { return file.size() > 1 && file[0] == 0xFF && file[1] == 0xD8 ? ".jpg" : ".png"; }

/* Occlusion, roughness and metallic in one map; what is missing is neutral. */
bool pack(const std::vector<Decoded> &all, Surface *out, std::string *why) {
    const Picture *any = nullptr;
    for (const Decoded &d : all) if (channel_of(d.role) >= 0) any = &d.picture;
    if (!any) return true;
    std::vector<uint8_t> orm((size_t)any->w * any->h * 4);
    const uint8_t neutral[4] = { 255, 255, 0, 255 };
    for (size_t i = 0; i < orm.size(); ++i) orm[i] = neutral[i % 4];
    for (const Decoded &d : all) {
        const int channel = channel_of(d.role);
        if (channel < 0) continue;
        if (d.picture.w != any->w || d.picture.h != any->h) return fail(why, "the maps differ in size");
        for (size_t i = 0; i < orm.size(); i += 4) orm[i + (size_t)channel] = d.picture.rgba[i];
    }
    out->files.push_back({ "orm.png", daiimg::encode_png_rgb(orm.data(), any->w, any->h) });
    return true;
}

/* A picture averaged onto the grid, one value per cell. */
template <class Value> std::vector<double> averaged(const Picture &p, Value value) {
    std::vector<double> sum((size_t)GRID * GRID, 0), count(sum.size(), 0);
    for (uint32_t y = 0; y < p.h; ++y)
        for (uint32_t x = 0; x < p.w; ++x) {
            const size_t cell = (size_t)y * GRID / p.h * GRID + (size_t)x * GRID / p.w;
            sum[cell] += value(&p.rgba[((size_t)y * p.w + x) * 4]);
            count[cell] += 1;
        }
    for (size_t i = 0; i < sum.size(); ++i) sum[i] /= std::max(1.0, count[i]);
    return sum;
}

/* Nobody says how deep a height map is, but the normal map knows: its slope is
 * the height's times the depth we look for. Least squares over the tile. */
double measure_relief(const Picture &height, const Picture &normal, double tile_m) {
    const auto lean = [](int channel) {
        return [channel](const uint8_t *px) {
            const double n = px[channel] / 127.5 - 1, z = std::max(0.1, px[2] / 127.5 - 1);
            return n / z;
        };
    };
    const std::vector<double> h = averaged(height, [](const uint8_t *px) { return px[0] / 255.0; });
    const std::vector<double> x = averaged(normal, lean(0)), y = averaged(normal, lean(1));
    double hh = 0, hn = 0, nn = 0;
    const auto at = [&](int row, int column) {
        return h[(size_t)((row + GRID) % GRID) * GRID + (size_t)((column + GRID) % GRID)];
    };
    for (int row = 0; row < GRID; ++row)
        for (int column = 0; column < GRID; ++column) {
            const size_t i = (size_t)row * GRID + column;
            /* red leans against a rise along +u, green (up in the picture) along one down the rows */
            const double du = (at(row, column + 1) - at(row, column - 1)) * GRID / 2;
            const double dv = (at(row + 1, column) - at(row - 1, column)) * GRID / 2;
            hh += du * du + dv * dv;
            hn += -x[i] * du + y[i] * dv;
            nn += x[i] * x[i] + y[i] * y[i];
        }
    if (hh <= 0 || nn <= 0 || hn / std::sqrt(hh * nn) < MIN_CORRELATION) return 0;
    return hn / hh * tile_m;
}

} // namespace

std::string Surface::file(const std::string &map) const {
    for (const File &f : files) if (f.name.compare(0, map.size() + 1, map + ".") == 0) return f.name;
    return "";
}

bool make_surface(const Asset &asset, double tile_m, Surface *out, std::string *why) {
    std::vector<Decoded> decoded;
    for (const Map &map : asset.maps) {
        Decoded d{ map.role, {} };
        std::string error;
        if (!gputex::read_picture(map.file.data(), map.file.size(), &d.picture, &error) || !error.empty())
            return fail(why, std::string("the ") + name_of(map.role) + " map is not a usable picture: " + error);
        if (channel_of(map.role) < 0) out->files.push_back({ std::string(name_of(map.role)) + extension_of(map.file), map.file });
        decoded.push_back(std::move(d));
    }
    const Picture *color = find(decoded, Role::COLOR), *normal = find(decoded, Role::NORMAL);
    const Picture *height = find(decoded, Role::HEIGHT);
    if (!color) return fail(why, asset.id + " has no colour map");
    out->width = color->w;
    out->height = color->h;
    if (height && normal) out->relief_m = measure_relief(*height, *normal, tile_m);
    return pack(decoded, out, why);
}

} // namespace daiasset
