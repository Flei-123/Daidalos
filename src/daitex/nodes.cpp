#include "nodes.hpp"

namespace daitex {

namespace {

const ParamType SEED = { "seed", 0, 0, 999, 1, "moves this node to another pattern" };
const ParamType CELLS_Y = { "cells_y", 0, 0, 64, 1, "cells from top to bottom; 0 = the same as cells" };
const ParamType RADIUS = { "radius", 2, 0, 32, 1, "reach in pixels, used when size is 0" };
const ParamType SIZE = { "size", 0, 0, 0.25f, 0.001f, "reach as a share of the tile, the same look at every resolution" };

std::vector<NodeType> make_types() {
    return {
        { "noise", "Fractal noise. ridged = sharp crests, worley = distance to random points.",
          "value perlin ridged worley", {}, node_noise,
          { { "cells", 8, 1, 64, 1, "features across the tile" }, CELLS_Y,
            { "octaves", 1, 1, 8, 1, "layers of finer detail" },
            { "gain", 0.5f, 0, 1, 0.01f, "how strong each finer layer is" },
            { "lacunarity", 2, 1, 4, 0.05f, "how much finer each layer is" }, SEED } },
        { "cells", "Voronoi cells: distance to the middle, distance to the border (F2 - F1), a random grey per cell.",
          "", { "distance", "edge", "id" }, node_cells,
          { { "cells", 8, 1, 64, 1, "cells across the tile" }, CELLS_Y,
            { "jitter", 0.9f, 0, 1, 0.01f, "0 = a grid, 1 = fully random" }, SEED } },
        { "scales", "Overlapping scales, tips towards +v: height, distance to the rim, a random grey per scale.",
          "", { "height", "edge", "id" }, node_scales,
          { { "rows", 16, 2, 64, 2, "rows of scales, always even" },
            { "cols", 12, 1, 64, 1, "scales per row" },
            { "overlap", 0.8f, 0.1f, 2, 0.01f, "how far a scale covers the next row, in rows" },
            { "width", 1.15f, 0.5f, 2, 0.01f, "width of a scale, in columns" },
            { "point", 0.3f, 0, 1, 0.01f, "0 = round tips, 1 = pointed" },
            { "bevel", 0.18f, 0, 1, 0.01f, "how softly the rim falls off" },
            { "tilt", 0.7f, 0, 1, 0.01f, "how much a scale rises towards its tip" },
            { "keel", 0.3f, 0, 1, 0.01f, "ridge along the middle" },
            { "jitter", 0.4f, 0, 1, 0.01f, "differences in size, place and height" }, SEED } },
        { "scatter", "Single pieces strewn about, pointing along +v: height (0 = bare ground), distance to the rim, "
          "a random grey per piece.",
          "needle leaf chip", { "height", "edge", "id" }, node_scatter,
          { { "cells", 16, 1, 64, 1, "cells across the tile the pieces are spread over" },
            { "density", 2, 1, 16, 1, "pieces per cell" },
            { "length", 2, 0.1f, 8, 0.1f, "length in cells" },
            { "width", 0.06f, 0.01f, 1, 0.01f, "width as a share of the length" },
            { "spread", 0.3f, 0, 1, 0.01f, "0 = all along +v, 1 = every direction" }, SEED } },
        { "gradient", "A ramp across the tile.", "x y radial diag", {}, node_gradient,
          { { "from", 0, 0, 1, 0.01f, "value at the start" }, { "to", 1, 0, 1, 0.01f, "value at the end" } } },
        { "brick", "Courses with mortar, every other row shifted.", "", {}, node_brick,
          { { "rows", 8, 1, 32, 1, "courses" }, { "cols", 4, 1, 32, 1, "bricks per course" },
            { "gap", 0.04f, 0, 0.5f, 0.005f, "mortar width" }, { "shift", 0.5f, 0, 1, 0.01f, "offset of every other row" },
            { "bevel", 0.05f, 0, 0.5f, 0.005f, "rounded edge" },
            { "variation", 0, 0, 1, 0.01f, "difference in height per brick" } } },
        { "checker", "0 and 1 in turn.", "", {}, node_checker,
          { { "rows", 4, 1, 32, 1, "rows" }, { "cols", 4, 1, 32, 1, "columns" } } },
        { "const", "One value, or one colour with \"rgb\".", "", {}, node_const,
          { { "value", 0.5f, 0, 1, 0.01f, "the value" } } },
        { "image", "A picture file, \"file\" beside the graph: PNG, JPEG or KTX2. colour is averaged as light, data as it is "
          "(heights, masks); alpha is where the picture covers the tile.",
          "colour data alpha", {}, node_image,
          { { "x", 0, 0, 1, 0.01f, "left edge on the tile" }, { "y", 0, 0, 1, 0.01f, "top edge on the tile" },
            { "width", 1, 0, 1, 0.01f, "share of the tile it covers" },
            { "height", 1, 0, 1, 0.01f, "share of the tile it covers" },
            { "repeat", 1, 1, 16, 1, "times side by side: a small photograph under large marks" } } },
        { "patch", "One shape on an empty tile: a sign's plate, a sole, a puddle.", "box ellipse triangle", {}, node_patch,
          { { "x", 0.5f, 0, 1, 0.005f, "middle" }, { "y", 0.5f, 0, 1, 0.005f, "middle, from the top" },
            { "width", 0.8f, 0, 1, 0.005f, "share of the tile" }, { "height", 0.8f, 0, 1, 0.005f, "share of the tile" },
            { "round", 0.02f, 0, 0.5f, 0.005f, "radius of the corners" },
            { "soft", 0, 0, 1, 0.005f, "width of the fading rim" } } },
        { "runs", "Liquid that ran down from one height: depth in the run (1 = its spine), the way from top to end, "
          "a random grey per run.",
          "", { "depth", "along", "id" }, node_runs,
          { { "count", 8, 1, 64, 1, "runs side by side" }, { "length", 0.8f, 0.02f, 1, 0.01f, "of the longest" },
            { "width", 0.05f, 0.002f, 0.5f, 0.002f, "of the widest" },
            { "top", 0.05f, 0, 1, 0.01f, "where they start, from the top" },
            { "spread", 0.9f, 0, 1, 0.01f, "share of the tile's width they start on" },
            { "uneven", 0.8f, 0, 1, 0.01f, "differences in length and width" },
            { "wander", 0.02f, 0, 0.3f, 0.005f, "how far they stray sideways" },
            { "taper", 0.5f, 0, 0.98f, 0.01f, "how much thinner they get" },
            { "bulb", 0.3f, 0, 2, 0.05f, "how much wider the drop at the end is" }, SEED } },
        { "text", "Words, \"text\" with \\n between rows, in the letters of a \"font\" file seen from the graph.",
          "", {}, node_text,
          { { "x", 0.5f, 0, 1, 0.005f, "middle of the rows" }, { "y", 0.5f, 0, 1, 0.005f, "middle of the block, from the top" },
            { "height", 0.1f, 0.01f, 1, 0.005f, "of a capital letter" },
            { "tracking", 0.03f, -0.2f, 1, 0.01f, "more room between letters, in heights" },
            { "leading", 1.5f, 0.5f, 4, 0.05f, "from row to row, in heights" } } },
        { "warp", "Moves \"in\" about by the grey field \"in_b\" (0.5 = stays).", "", {}, node_warp,
          { { "strength", 0.05f, 0, 0.5f, 0.005f, "reach in tiles" } } },
        { "mix", "Two images by \"factor\", or pixel by pixel by \"fac\".", "mix add sub mul min max screen overlay", {}, node_mix,
          { { "factor", 0.5f, 0, 1, 0.01f, "share of in_b when fac is not connected" } } },
        { "height_blend", "Lays the height \"in_b\" over the height \"in\": it fills the pits first. "
          "Gives the mask, the joint height and the seam between the two.",
          "", { "mask", "height", "seam" }, node_height_blend,
          { { "cover", 0.5f, 0, 1, 0.01f, "how much of in_b there is when fac is not connected" },
            { "soft", 0.15f, 0.01f, 1, 0.01f, "width of the transition" } } },
        { "levels", "Contrast. out_min above out_max inverts.", "", {}, node_levels,
          { { "in_min", 0, 0, 1, 0.01f, "becomes out_min" }, { "in_max", 1, 0, 1, 0.01f, "becomes out_max" },
            { "out_min", 0, 0, 1, 0.01f, "darkest result" }, { "out_max", 1, 0, 1, 0.01f, "brightest result" },
            { "gamma", 1, 0.1f, 4, 0.02f, "above 1 lifts the middle" } } },
        { "colorramp", "Grey in, colour out, by \"stops\".", "", {}, node_colorramp, {} },
        { "blur", "A soft copy.", "", {}, node_blur,
          { RADIUS, SIZE, { "passes", 2, 1, 4, 1, "3 is close to a gaussian" } } },
        { "edges", "Where a height sticks out (outer), lies in a groove (inner), or either (both).",
          "outer inner both", {}, node_edges,
          { { "radius", 4, 0, 32, 1, RADIUS.help }, SIZE,
            { "strength", 4, 0, 16, 0.1f, "contrast of the mask" } } },
        { "normal", "Normal map of a height, +Y up. Without one, the graph's \"height\" output and relief_m give it.",
          "", {}, node_normal, { { "strength", 1, 0, 8, 0.05f, "steepness" } } },
        { "ao", "Ambient occlusion of a height.", "", {}, node_ao,
          { { "radius", 8, 0, 32, 1, RADIUS.help }, SIZE, { "strength", 1, 0, 4, 0.05f, "darkness" } } },
    };
}

} // namespace

const std::vector<NodeType> &node_types() {
    static const std::vector<NodeType> types = make_types();
    return types;
}

const std::vector<ParamType> &graph_params() {
    static const std::vector<ParamType> params = {
        { "resolution", 256, (float)MIN_RESOLUTION, (float)MAX_RESOLUTION, 1, "pixels along one edge" },
        { "seed", 0, 0, 99999, 1, "another surface of the same kind" },
        { "tiling_m", 1, 0.1f, 16, 0.05f, "metres one tile covers" },
        { "relief_m", 0, 0, 0.5f, 0.001f, "metres between height 0 and height 1" },
    };
    return params;
}

const NodeType *find_node_type(const std::string &name) {
    for (const NodeType &t : node_types()) if (name == t.name) return &t;
    return nullptr;
}

namespace {

const ParamType *find_param(const std::vector<ParamType> &params, const std::string &key) {
    for (const ParamType &p : params) if (key == p.key) return &p;
    return nullptr;
}

} // namespace

float param_of(const Node &n, const char *key) {
    for (const Param &p : n.params) if (p.key == key) return p.value;
    const NodeType *type = find_node_type(n.type);
    const ParamType *param = type ? find_param(type->params, key) : nullptr;
    return param ? param->standard : 0.0f;
}

std::string kind_of(const Node &n) {
    if (!n.kind.empty()) return n.kind;
    const NodeType *type = find_node_type(n.type);
    const std::string kinds = type ? type->kinds : "";
    return kinds.substr(0, kinds.find(' '));
}

bool param_range(const char *type, const char *key, float *lo, float *hi, float *step) {
    *lo = 0.0f; *hi = 1.0f; *step = 0.01f;
    const NodeType *node = *type ? find_node_type(type) : nullptr;
    if (*type && !node) return false;
    const ParamType *p = find_param(node ? node->params : graph_params(), key);
    if (!p) return false;
    *lo = p->lo; *hi = p->hi; *step = p->step;
    return true;
}

} // namespace daitex
