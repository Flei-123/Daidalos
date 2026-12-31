// Parts put together: each part once, placed any number of times in nested groups.
#ifndef DAI_CAD_ASSEMBLY_HPP
#define DAI_CAD_ASSEMBLY_HPP

#include "cad.hpp"

namespace daicad {

/* A placed part, or a group of placed things that moves as one. */
struct Occurrence {
    std::string name;
    int         part = -1;              /* index into Assembly::parts, -1 = a group */
    Rigid       pose;                   /* in the group around it */
    std::vector<Occurrence> children;
};

struct Assembly {
    std::vector<Part> parts;
    Occurrence        root;
};

struct Overlap {
    std::string first, second;          /* paths of names, "arm/link" */
    double      volume = 0;             /* mm^3 they share */
};

struct AssemblyMeasures {
    int    placed = 0;                  /* parts, counted as often as they are used */
    double grams = 0;                   /* of the parts whose material is known */
    V3     low = v3(0, 0, 0), high = v3(0, 0, 0);
};

/* { "name", "parts": [recipe, ...], "children": [{ "name", "part": index | "children", "move", "rotate" }] } */
bool build_assembly(const std::string &json, Assembly &out, std::string *error);

AssemblyMeasures measure(const Assembly &assembly);

/* Pairs that share more than `above` mm^3. Facets cut corners, so a shaft in a bore
 * of its own size already shares a sliver: keep `above` over that. */
std::vector<Overlap> overlaps(const Assembly &assembly, double above);

/* .step, .stp or .glb. */
bool save_assembly(const Assembly &assembly, const std::string &path, std::string *error);

}  // namespace daicad

#endif
