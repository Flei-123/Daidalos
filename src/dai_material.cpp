// Materials as files. See include/dai_material.h for why.

#include "dai_material.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

const char *MAGIC = "daidalos-material";
const int   FORMAT_VERSION = 1;

const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t') ++p;
    return p;
}

// One word, and where the rest of the line starts.
const char *token(const char *p, std::string &out) {
    p = skip_ws(p);
    out.clear();
    while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') out += *p++;
    return p;
}

void parse_floats(const char *p, float *out, int n) {
    for (int i = 0; i < n; ++i) {
        p = skip_ws(p);
        if (!*p || *p == '\n' || *p == '\r') return;
        char *end = nullptr;
        float v = std::strtof(p, &end);
        if (end == p) return;
        out[i] = v;
        p = end;
    }
}

// A float, short: 0.35 not 0.349999994. The rest of this engine's text formats
// do the same, and for the same reason - these files are read by people.
std::string fstr(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.6g", (double)v);
    return buf;
}

// The rest of the line, trimmed. A path is not a token: "Textures/old wall.png"
// is one file, and splitting it on the space would load neither half.
std::string rest_of_line(const char *p) {
    p = skip_ws(p);
    std::string out = p;
    while (!out.empty() && (out.back() == '\r' || out.back() == '\n' ||
                            out.back() == ' '  || out.back() == '\t'))
        out.pop_back();
    return out;
}

struct MapSlot {
    const char *key;
    char (dai_matfile::*path)[DAI_MATFILE_PATH];
};

const MapSlot MAP_SLOTS[] = {
    { "base_color_map", &dai_matfile::base_color_map },
    { "orm_map", &dai_matfile::orm_map },
    { "normal_map", &dai_matfile::normal_map },
    { "emissive_map", &dai_matfile::emissive_map },
    { "detail_map", &dai_matfile::detail_map },
};

struct Tint {
    const char *key;
    dai_vec3 dai_matfile::*color;
};

const Tint TINTS[] = {
    { "color", &dai_matfile::color },
    { "emissive_color", &dai_matfile::emissive_color },
};

// A number with its limits, or a switch. Clamped on the way in, not at every
// use: a negative roughness reaching the renderer is a NaN three functions
// later.
struct Field {
    const char *key;
    float dai_matfile::*number;
    float lo, hi;
    int dai_matfile::*on;
};

const float NO_LIMIT = 1e30f;

const Field SURFACE_FIELDS[] = {
    { "roughness", &dai_matfile::roughness, 0.02f, 1.0f, nullptr },
    { "metallic", &dai_matfile::metallic, 0.0f, 1.0f, nullptr },
    { "transparency", &dai_matfile::transparency, 0.0f, 1.0f, nullptr },
    { "emissive", &dai_matfile::emissive, 0.0f, NO_LIMIT, nullptr },
    { "charred", &dai_matfile::charred, 0.0f, 1.0f, nullptr },
    { "embers", &dai_matfile::embers, 0.0f, NO_LIMIT, nullptr },
    { "thickness", &dai_matfile::thickness, 0.0f, NO_LIMIT, nullptr },
    { "refraction", &dai_matfile::refraction, 1.0f, 3.0f, nullptr },
    { "cracks", &dai_matfile::cracks, 0.0f, 1.0f, nullptr },
    { "drops", &dai_matfile::drops, 0.0f, 1.0f, nullptr },
    { "slime", &dai_matfile::slime, 0.0f, 1.0f, nullptr },
};

// How the maps are read; written below them.
const Field MAP_FIELDS[] = {
    { "normal_strength", &dai_matfile::normal_strength, 0.0f, 4.0f, nullptr },
    { "triplanar", nullptr, 0.0f, 0.0f, &dai_matfile::triplanar },
    { "triplanar_scale", &dai_matfile::triplanar_scale, -NO_LIMIT, NO_LIMIT, nullptr },
    // below 1 the three projections wash into mud
    { "triplanar_blend", &dai_matfile::triplanar_blend, 1.0f, 16.0f, nullptr },
    { "detail_repeat", &dai_matfile::detail_repeat, -NO_LIMIT, 256.0f, nullptr },
    { "detail_strength", &dai_matfile::detail_strength, 0.0f, 4.0f, nullptr },
    { "anti_tile", nullptr, 0.0f, 0.0f, &dai_matfile::anti_tile },
};

float clamped(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void read_field(const Field &f, const char *text, dai_matfile *m) {
    if (!f.on) {
        parse_floats(text, &(m->*(f.number)), 1);
        m->*(f.number) = clamped(m->*(f.number), f.lo, f.hi);
        return;
    }
    float v = 1.0f;                            // the key alone means on
    parse_floats(text, &v, 1);
    m->*(f.on) = v != 0.0f;
}

void read_tint(const char *text, dai_vec3 *c) {
    parse_floats(text, &c->x, 3);
    for (float *v : { &c->x, &c->y, &c->z }) *v = clamped(*v, 0.0f, 1.0f);
}

// A key nobody knows is from a newer editor. Skipped, not refused: a file that
// will not open is worse than a field that is not understood.
void read_line(const std::string &key, const char *rest, dai_matfile *m) {
    for (const Tint &tint : TINTS) if (key == tint.key) read_tint(rest, &(m->*(tint.color)));
    for (const MapSlot &slot : MAP_SLOTS)
        if (key == slot.key) std::snprintf(m->*(slot.path), DAI_MATFILE_PATH, "%s", rest_of_line(rest).c_str());
    for (const Field &f : SURFACE_FIELDS) if (key == f.key) read_field(f, rest, m);
    for (const Field &f : MAP_FIELDS) if (key == f.key) read_field(f, rest, m);
}

template <size_t N>
void write_fields(const Field (&fields)[N], const dai_matfile &m, const dai_matfile *standard, std::string *text) {
    for (const Field &f : fields) {
        const float value = f.on ? (float)(m.*(f.on) != 0) : m.*(f.number);
        if (standard && value == (f.on ? (float)(standard->*(f.on)) : standard->*(f.number))) continue;
        *text += std::string(f.key) + " " + fstr(value) + "\n";
    }
}

bool same(const dai_vec3 &a, const dai_vec3 &b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// With `standard` only what differs from it, which keeps the files short and an
// existing project's diff empty; without it every key.
std::string file_text(const dai_matfile &m, const dai_matfile *standard) {
    std::string text = std::string(MAGIC) + " " + std::to_string(FORMAT_VERSION) + "\n";
    for (const Tint &tint : TINTS) {
        const dai_vec3 c = m.*(tint.color);
        if (standard && same(c, standard->*(tint.color))) continue;
        text += std::string(tint.key) + " " + fstr(c.x) + " " + fstr(c.y) + " " + fstr(c.z) + "\n";
    }
    write_fields(SURFACE_FIELDS, m, standard, &text);
    for (const MapSlot &slot : MAP_SLOTS)
        if (!standard || (m.*(slot.path))[0]) text += std::string(slot.key) + " " + m.*(slot.path) + "\n";
    write_fields(MAP_FIELDS, m, standard, &text);
    return text;
}

size_t copy_out(const std::string &text, char *buf, size_t buf_size) {
    if (buf && buf_size) {
        const size_t n = text.size() < buf_size - 1 ? text.size() : buf_size - 1;
        std::memcpy(buf, text.data(), n);
        buf[n] = 0;
    }
    return text.size();
}

} // namespace

dai_matfile dai_matfile_default(void) {
    dai_matfile m{};
    m.color = dai_vec3{ 0.8f, 0.8f, 0.8f };
    m.roughness = 0.5f;
    m.emissive_color = dai_vec3{ 1.0f, 1.0f, 1.0f };
    m.normal_strength = 1.0f;
    m.triplanar_scale = 1.0f;   /* one repeat per metre */
    m.triplanar_blend = 4.0f;
    m.detail_repeat = 8.0f;
    m.detail_strength = 1.0f;
    m.refraction = 1.5f;        /* window glass */
    return m;
}

dai_result dai_matfile_from_text(dai_matfile *out, const char *text, size_t len) {
    if (!out || !text) return DAI_ERR_INVALID_ARG;
    *out = dai_matfile_default();

    std::string all(text, len);
    size_t pos = 0;
    bool seen_header = false;
    while (pos <= all.size()) {
        size_t nl = all.find('\n', pos);
        std::string line = all.substr(pos, nl == std::string::npos ? nl : nl - pos);
        pos = nl == std::string::npos ? all.size() + 1 : nl + 1;

        const char *p = skip_ws(line.c_str());
        if (!*p || *p == '\r' || *p == '#') continue;
        std::string key;
        const char *after = token(p, key);
        if (seen_header) { read_line(key, after, out); continue; }
        // The header is not decoration: it is what stops a .txt that happens
        // to be in the folder from loading as a material and silently painting
        // something grey.
        if (key != MAGIC) return DAI_ERR_FILE;
        seen_header = true;
    }
    if (!seen_header) return DAI_ERR_FILE;
    // A repeat of nothing is not a wish, it is a division by zero later on.
    const dai_matfile standard = dai_matfile_default();
    if (out->triplanar_scale <= 0.0f) out->triplanar_scale = standard.triplanar_scale;
    if (out->detail_repeat <= 0.0f) out->detail_repeat = standard.detail_repeat;
    return DAI_OK;
}

size_t dai_matfile_to_text(const dai_matfile *m, char *buf, size_t buf_size) {
    if (!m) return 0;
    const dai_matfile standard = dai_matfile_default();
    return copy_out(file_text(*m, &standard), buf, buf_size);
}

// For CREATING a material: a new file that is one header line long is
// technically correct and completely unhelpful - you open it to change the
// colour and there is no colour line to change.
size_t dai_matfile_to_text_full(const dai_matfile *m, char *buf, size_t buf_size) {
    return m ? copy_out(file_text(*m, nullptr), buf, buf_size) : 0;
}

dai_result dai_matfile_load(dai_matfile *out, const char *path, char *err, size_t err_size) {
    if (err && err_size) err[0] = 0;
    if (!out || !path || !*path) return DAI_ERR_INVALID_ARG;
    FILE *f = std::fopen(path, "rb");
    if (!f) {
        if (err && err_size) std::snprintf(err, err_size, "cannot open '%s'", path);
        return DAI_ERR_FILE;
    }
    std::string text;
    char chunk[4096];
    size_t got;
    while ((got = std::fread(chunk, 1, sizeof(chunk), f)) > 0) text.append(chunk, got);
    std::fclose(f);
    dai_result r = dai_matfile_from_text(out, text.data(), text.size());
    if (r != DAI_OK && err && err_size)
        std::snprintf(err, err_size, "'%s' is not a daidalos material", path);
    return r;
}

dai_result dai_matfile_save(const dai_matfile *m, const char *path) {
    if (!m || !path || !*path) return DAI_ERR_INVALID_ARG;
    const dai_matfile standard = dai_matfile_default();
    const std::string text = file_text(*m, &standard);
    FILE *f = std::fopen(path, "wb");
    if (!f) return DAI_ERR_FILE;
    size_t wrote = std::fwrite(text.data(), 1, text.size(), f);
    int ok = std::fclose(f) == 0 && wrote == text.size();
    return ok ? DAI_OK : DAI_ERR_FILE;
}

int dai_matfile_is_file(const char *path) {
    if (!path) return 0;
    size_t n = std::strlen(path);
    const char *ext = ".daimat";
    size_t e = std::strlen(ext);
    if (n <= e) return 0;
    // Case insensitive: Windows hands back whatever the user typed.
    for (size_t i = 0; i < e; ++i) {
        char a = path[n - e + i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != ext[i]) return 0;
    }
    return 1;
}
