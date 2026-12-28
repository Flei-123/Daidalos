// A .daitex file in memory: a list of nodes and the slots they feed.
// Format: docs/DAITEX.md.
#ifndef DAI_DAITEX_GRAPH_HPP
#define DAI_DAITEX_GRAPH_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct dai_font;
namespace gputex { struct Picture; }

namespace daitex {

/* The span of the literal lets the inspector write a slider's value back into
 * the exact place it came from, instead of re-serialising a file it did not
 * write and losing the author's formatting. */
struct Param {
    std::string key;
    float       value = 0.0f;
    size_t      span_at = 0;
    size_t      span_len = 0;
};

struct Stop {
    float t = 0.0f;
    float rgb[3] = { 0, 0, 0 };
};

/* What a node reads: a node above it, all of it or one channel ("bark.edge"). */
struct Input {
    static const int NONE = -1;
    int node = NONE;
    int channel = NONE;           /* NONE = as it is, grey or colour */
    bool used() const { return node != NONE; }
};

struct Node {
    std::string id;
    std::string type;             /* one of node_types()                     */
    std::string kind;             /* the type's variant: "perlin", "add", .. */
    Input a, b, fac;              /* "in", "in_b", "fac"                     */
    std::vector<Param> params;
    std::vector<Stop>  stops;
    float rgb[3] = { 0, 0, 0 };   /* const, when it is a colour              */
    bool  has_rgb = false;
    std::shared_ptr<const gputex::Picture> picture;   /* image: its "file"    */
    std::string text;                                 /* text: what it says     */
    std::shared_ptr<const dai_font> font;             /* text: its "font"       */
};

/* An output slot: a node, or a number where one value covers everything. */
struct Slot {
    std::string node;             /* as written, empty for a number          */
    Input       input;
    float       value = 0.0f;
    bool        is_node = false;
};

struct Graph {
    std::string name;
    uint32_t    resolution = 256;
    uint32_t    seed = 0;
    float       tiling_m = 1.0f;  /* metres one tile covers                  */
    float       relief_m = 0.0f;  /* metres between height 0 and height 1    */
    bool        detail = false;   /* bakes to one close-up map, not to a surface */
    std::vector<Node> nodes;
    Slot base_color, occlusion, roughness, metallic, normal, height, emissive;
    Slot opacity;                 /* where a mark covers what it is laid on  */
    std::vector<std::string> files;   /* the pictures and fonts it reads     */
    std::string text;             /* the file, verbatim: see Param::span_at  */
    /* Things that bake but are probably not meant: an unknown node type, a
     * misspelled parameter, a node nobody reads. */
    std::vector<std::string> warnings;

    bool glows() const { return emissive.is_node || emissive.value > 0.0f; }
    bool covers_all() const { return !opacity.is_node && opacity.value >= 1.0f; }
    /* Every output, for whoever walks along what the graph is read by. */
    std::vector<const Slot *> outputs() const {
        return { &base_color, &opacity, &occlusion, &roughness, &metallic, &normal, &height, &emissive };
    }
};

const uint32_t MIN_RESOLUTION = 16, MAX_RESOLUTION = 2048;

/* A graph that cannot mean anything is refused with a reason; one that is only
 * odd gets a warning. Pictures are looked for in `folder`. */
bool parse(const char *text, size_t len, const std::string &folder, Graph *g, std::string *err);
bool parse(const char *text, Graph *g, std::string *err);
bool parse_file(const char *path, Graph *g, std::string *err);
bool read_file(const char *path, std::string *out);

/* `path` as seen from `folder`; an absolute one stays as it is. */
std::string path_in(const std::string &folder, const std::string &path);

} // namespace daitex

#endif
