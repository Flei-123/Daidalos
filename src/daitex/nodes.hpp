// The node types: one table that the parser, the baker, the inspector's sliders
// and the agent documentation all read.
//
// Adding one: write its function in a nodes_*.cpp, add a row to nodes.cpp.
#ifndef DAI_DAITEX_NODES_HPP
#define DAI_DAITEX_NODES_HPP

#include "graph.hpp"
#include "image.hpp"

namespace daitex {

struct ParamType {
    const char *key;
    float       standard, lo, hi, step;
    const char *help;
};

struct NodeInputs {
    View a, b, fac;
};

struct NodeType {
    const char *name;
    const char *help;
    const char *kinds;            /* space separated, the first is the standard */
    const char *channels[3];      /* names for r, g, b when they differ */
    void      (*evaluate)(const Node &n, const NodeInputs &in, const Graph &g, Image &out);
    std::vector<ParamType> params;
};

const std::vector<NodeType> &node_types();
const NodeType              *find_node_type(const std::string &name);
const std::vector<ParamType> &graph_params();   /* resolution, seed, ... */

/* The value in the file, or the table's standard value. */
float param_of(const Node &n, const char *key);
/* The node's kind, or the type's first one. */
std::string kind_of(const Node &n);

/* The slider range of a parameter; type "" asks for the graph's own. Returns
 * false, and 0..1, for one nobody declared. */
bool param_range(const char *type, const char *key, float *lo, float *hi, float *step);

/* nodes_generate.cpp */
void node_noise(const Node &, const NodeInputs &, const Graph &, Image &);
void node_cells(const Node &, const NodeInputs &, const Graph &, Image &);
void node_scales(const Node &, const NodeInputs &, const Graph &, Image &);
/* nodes_scatter.cpp */
void node_scatter(const Node &, const NodeInputs &, const Graph &, Image &);
/* nodes_shape.cpp */
void node_gradient(const Node &, const NodeInputs &, const Graph &, Image &);
void node_brick(const Node &, const NodeInputs &, const Graph &, Image &);
void node_checker(const Node &, const NodeInputs &, const Graph &, Image &);
void node_const(const Node &, const NodeInputs &, const Graph &, Image &);
/* nodes_image.cpp */
void node_image(const Node &, const NodeInputs &, const Graph &, Image &);
/* nodes_combine.cpp */
void node_mix(const Node &, const NodeInputs &, const Graph &, Image &);
void node_height_blend(const Node &, const NodeInputs &, const Graph &, Image &);
void node_levels(const Node &, const NodeInputs &, const Graph &, Image &);
void node_colorramp(const Node &, const NodeInputs &, const Graph &, Image &);
/* nodes_filter.cpp */
void node_blur(const Node &, const NodeInputs &, const Graph &, Image &);
void node_warp(const Node &, const NodeInputs &, const Graph &, Image &);
void node_edges(const Node &, const NodeInputs &, const Graph &, Image &);
void node_normal(const Node &, const NodeInputs &, const Graph &, Image &);
void node_ao(const Node &, const NodeInputs &, const Graph &, Image &);

} // namespace daitex

#endif
