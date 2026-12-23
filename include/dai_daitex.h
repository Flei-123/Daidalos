/*
 * The procedural texture baker: a `.daitex` node graph in, material maps out.
 * C++ only. Format, nodes and templates: docs/DAITEX.md; code: src/daitex.
 *
 *     daitex::Graph g;
 *     std::string err;
 *     if (!daitex::parse_file("assets/textures/rust.daitex", &g, &err)) ...
 *     daitex::Bake b;
 *     daitex::bake(g, &b);                       // RGBA8 maps
 *     daitex::write_maps(b, path, &err);         // the PNGs beside the graph
 *
 * Same graph plus same seed = the same bits on every machine, on any number of
 * cores. Node graphs are an authoring tool; the renderer consumes maps.
 */
#ifndef DAI_DAITEX_H
#define DAI_DAITEX_H

#include "../src/daitex/bake.hpp"
#include "../src/daitex/graph.hpp"
#include "../src/daitex/library.hpp"
#include "../src/daitex/maps.hpp"
#include "../src/daitex/nodes.hpp"

#endif
