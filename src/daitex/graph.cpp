#include "graph.hpp"

#include "nodes.hpp"

#include "../dai_file.hpp"
#include "../dai_json.hpp"
#include "../font/font_data.hpp"
#include "../gputex/picture.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daitex {

namespace {

using Json = daijson::Value;

bool fail(std::string *err, const std::string &why) {
    if (err) *err = why;
    return false;
}

size_t end_of_number(const std::string &text, size_t at) {
    while (at < text.size() && (std::strchr("+-.eE", text[at]) || (text[at] >= '0' && text[at] <= '9'))) ++at;
    return at;
}

/* Where each parameter's number is written. The JSON reader keeps no offsets,
 * so the node is found by its id and its keys inside its "params" block. */
void locate_params(const std::string &text, Node *n) {
    size_t at = std::string::npos;
    for (size_t k = text.find("\"id\""); k != std::string::npos; k = text.find("\"id\"", k + 4)) {
        const size_t open = text.find('"', text.find(':', k) + 1);
        const size_t close = open == std::string::npos ? open : text.find('"', open + 1);
        if (close == std::string::npos) return;
        if (text.compare(open + 1, close - open - 1, n->id) == 0) { at = k; break; }
    }
    if (at == std::string::npos) return;
    const size_t next_node = std::min(text.find("\"id\"", at + 4), text.size());
    const size_t block = text.find("\"params\"", at);
    if (block == std::string::npos || block > next_node) return;
    const size_t end = std::min(text.find('}', block), next_node);
    for (Param &p : n->params) {
        const size_t key = text.find("\"" + p.key + "\"", block);
        if (key == std::string::npos || key > end) continue;
        const size_t number = text.find_first_not_of(" \t\r\n", text.find(':', key) + 1);
        if (number == std::string::npos || number > end) continue;
        p.span_at = number;
        p.span_len = end_of_number(text, number) - number;
    }
}

void read_rgb(const Json *v, float out[3]) {
    if (v && v->size() == 3)
        for (size_t c = 0; c < 3; ++c) out[c] = (float)v->at(c)->num(0.0);
}

void read_params(const Json &j, Node &n) {
    const Json *params = j.get("params");
    if (!params || params->type != Json::OBJECT) return;
    for (const daijson::Member &m : params->members) {
        if (!m.value || m.value->type != Json::NUMBER) continue;
        Param p;
        p.key = m.key;
        p.value = (float)m.value->number;
        n.params.push_back(p);
    }
}

void read_stops(const Json &j, Node &n) {
    const Json *stops = j.get("stops");
    for (size_t i = 0; stops && i < stops->size(); ++i) {
        Stop s;
        s.t = clamp01((float)stops->at(i)->num_at("t", 0.0));
        read_rgb(stops->at(i)->get("rgb"), s.rgb);
        n.stops.push_back(s);
    }
}

bool list_has(const char *list, const std::string &word) {
    return (" " + std::string(list) + " ").find(" " + word + " ") != std::string::npos;
}

/* A filter hands its input's channels on under their old names: the edge of a
 * warped "scales" is still called edge. */
const Node &names_from(const std::vector<Node> &nodes, const Node &n) {
    const NodeType *type = find_node_type(n.type);
    const bool filter = type && !type->channels[0] && n.a.used() && n.a.channel == Input::NONE;
    return filter ? names_from(nodes, nodes[n.a.node]) : n;
}

int channel_of(const std::vector<Node> &nodes, const Node &source, const std::string &name) {
    const NodeType *type = find_node_type(names_from(nodes, source).type);
    for (int c = 0; type && c < 3; ++c)
        if (type->channels[c] && name == type->channels[c]) return c;
    if (name == "r") return 0;
    if (name == "g") return 1;
    if (name == "b") return 2;
    return Input::NONE;
}

bool load_picture(const std::string &path, Node *n, std::string *err) {
    std::vector<uint8_t> bytes;
    if (!daifile::read(path.c_str(), &bytes)) return fail(err, n->id + ": cannot read " + path);
    auto picture = std::make_shared<gputex::Picture>();
    std::string why;
    if (!gputex::read_picture(bytes.data(), bytes.size(), picture.get(), &why))
        return fail(err, n->id + ": " + path + ": " + why);
    n->picture = picture;
    return true;
}

bool load_font(const std::string &path, Node *n, std::string *err) {
    const float smallest = 2;       /* pixels: its atlas is not needed, the outlines are */
    const uint32_t range[2] = { 'H', 'H' };
    char why[256] = { 0 };
    n->font.reset(dai_font_load(path.c_str(), smallest, range, 1, why, sizeof(why)), dai_font_free);
    return n->font || fail(err, n->id + ": " + path + ": " + why);
}

struct Reader {
    Graph &g;
    const std::string &folder;

    void warn(const std::string &what) { g.warnings.push_back(what); }

    /* "bark" or "bark.edge". Only nodes above the reader count, which makes
     * the graph acyclic without a sort. */
    Input resolve(const std::string &name, const std::string &reader) {
        Input in;
        if (name.empty()) return in;
        const size_t dot = name.find('.');
        for (size_t i = 0; i < g.nodes.size(); ++i)
            if (g.nodes[i].id == name.substr(0, dot)) in.node = (int)i;
        if (!in.used()) {
            warn(reader + " reads \"" + name + "\", which is not a node above it");
            return in;
        }
        if (dot == std::string::npos) return in;
        in.channel = channel_of(g.nodes, g.nodes[in.node], name.substr(dot + 1));
        if (in.channel == Input::NONE) {
            warn(reader + ": \"" + name + "\" has no such channel");
            in.channel = 0;
        }
        return in;
    }

    void check(const Node &n) {
        const NodeType *type = find_node_type(n.type);
        if (!type) return warn(n.id + ": unknown node type \"" + n.type + "\" gives a flat 0.5");
        if (!n.kind.empty() && !list_has(type->kinds, n.kind))
            warn(n.id + ": " + n.type + " has no kind \"" + n.kind + "\"");
        for (const Param &p : n.params) {
            float lo, hi, step;
            if (!param_range(type->name, p.key.c_str(), &lo, &hi, &step))
                warn(n.id + ": " + n.type + " has no parameter \"" + p.key + "\"");
        }
    }

    bool picture(const std::string &file, Node *n, std::string *err) {
        if (file.empty()) return fail(err, n->id + ": an image needs a \"file\"");
        g.files.push_back(path_in(folder, file));
        return load_picture(g.files.back(), n, err);
    }

    bool words(const Json &j, Node *n, std::string *err) {
        n->text = j.str_at("text", "");
        const std::string file = j.str_at("font", "");
        if (file.empty()) return fail(err, n->id + ": text needs a \"font\", a .ttf or .otf file seen from the graph");
        g.files.push_back(path_in(folder, file));
        return load_font(g.files.back(), n, err);
    }

    bool node(const Json &j, std::string *err) {
        Node n;
        n.id = j.str_at("id", "");
        n.type = j.str_at("type", "");
        n.kind = j.str_at("kind", "");
        if (n.id.empty() || n.type.empty()) return fail(err, "every node needs an \"id\" and a \"type\"");
        if (n.id.find('.') != std::string::npos) return fail(err, "\"" + n.id + "\": an id has no dot, that picks a channel");
        n.a = resolve(j.str_at("in", ""), n.id);
        n.b = resolve(j.str_at("in_b", ""), n.id);
        n.fac = resolve(j.str_at("fac", ""), n.id);
        read_params(j, n);
        read_stops(j, n);
        n.has_rgb = j.get("rgb") && j.get("rgb")->size() == 3;
        read_rgb(j.get("rgb"), n.rgb);
        locate_params(g.text, &n);
        if (n.type == "image" && !picture(j.str_at("file", ""), &n, err)) return false;
        if (n.type == "text" && !words(j, &n, err)) return false;
        check(n);
        g.nodes.push_back(n);
        return true;
    }

    void slot(const Json &out, const char *key, Slot *s, float neutral) {
        s->value = neutral;
        const Json *v = out.get(key);
        if (!v) return;
        if (v->type == Json::NUMBER) s->value = (float)v->number;
        if (v->type != Json::STRING) return;
        s->node = v->str;
        s->input = resolve(v->str, std::string("output ") + key);
        s->is_node = s->input.used();
    }

    void warn_unused() {
        std::vector<bool> read(g.nodes.size(), false);
        auto mark = [&](const Input &in) { if (in.used()) read[in.node] = true; };
        for (const Node &n : g.nodes) { mark(n.a); mark(n.b); mark(n.fac); }
        for (const Slot *s : g.outputs()) mark(s->input);
        for (size_t i = 0; i < read.size(); ++i)
            if (!read[i]) warn(g.nodes[i].id + ": nothing reads this node");
    }
};

void read_header(const Json &root, Graph *g) {
    g->name = root.str_at("name", "");
    const int res = root.int_at("resolution", 256);
    g->resolution = std::min(MAX_RESOLUTION, (uint32_t)std::max((int)MIN_RESOLUTION, res));
    g->seed = (uint32_t)root.int_at("seed", 0);
    g->tiling_m = (float)root.num_at("tiling_m", 1.0);
    if (g->tiling_m <= 0.0f) g->tiling_m = 1.0f;
    g->relief_m = std::max(0.0f, (float)root.num_at("relief_m", 0.0));
    const Json *detail = root.get("detail");
    g->detail = detail && detail->type == Json::BOOL && detail->boolean;
}

} // namespace

bool parse(const char *text, size_t len, const std::string &folder, Graph *g, std::string *err) {
    if (!text || !g) return fail(err, "no text");
    daijson::Document doc;
    std::string why;
    if (!doc.parse(text, len, &why)) return fail(err, why);
    const Json *root = doc.root();
    if (!root || root->type != Json::OBJECT) return fail(err, "a .daitex is a JSON object");
    if (!root->get("daitex")) return fail(err, "missing \"daitex\" version");
    const Json *nodes = root->get("nodes"), *out = root->get("out");
    if (!nodes || nodes->type != Json::ARRAY || !nodes->size()) return fail(err, "a graph with no nodes bakes nothing");
    if (!out || out->type != Json::OBJECT)
        return fail(err, "missing \"out\": which node is base colour, which is height");

    *g = Graph();
    g->text.assign(text, len);
    read_header(*root, g);
    Reader reader{ *g, folder };
    for (size_t i = 0; i < nodes->size(); ++i)
        if (!reader.node(*nodes->at(i), err)) return false;
    reader.slot(*out, "base_color", &g->base_color, 0.8f);
    reader.slot(*out, "opacity", &g->opacity, 1.0f);
    reader.slot(*out, "occlusion", &g->occlusion, 1.0f);
    reader.slot(*out, "roughness", &g->roughness, 0.5f);
    reader.slot(*out, "metallic", &g->metallic, 0.0f);
    reader.slot(*out, "normal", &g->normal, 0.0f);
    reader.slot(*out, "height", &g->height, 0.0f);
    reader.slot(*out, "emissive", &g->emissive, 0.0f);
    reader.warn_unused();
    return true;
}

bool parse(const char *text, Graph *g, std::string *err) {
    return parse(text, text ? std::strlen(text) : 0, "", g, err);
}

bool read_file(const char *path, std::string *out) {
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    char chunk[4096];
    size_t n;
    out->clear();
    while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) out->append(chunk, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

bool parse_file(const char *path, Graph *g, std::string *err) {
    std::string text;
    if (!path || !read_file(path, &text)) return fail(err, std::string("cannot read ") + (path ? path : "(null)"));
    const size_t slash = std::string(path).find_last_of("/\\");
    return parse(text.c_str(), text.size(), slash == std::string::npos ? "" : std::string(path, slash), g, err);
}

std::string path_in(const std::string &folder, const std::string &path) {
    const bool absolute = path[0] == '/' || path[0] == '\\' || (path.size() > 1 && path[1] == ':');
    return absolute || folder.empty() ? path : folder + "/" + path;
}

} // namespace daitex
