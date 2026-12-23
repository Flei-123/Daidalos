// The surfaces that ship with the engine, compiled in: they are there on every
// platform and in every working directory.
//
// Adding one: a file in library/, a line in library.cpp.
#ifndef DAI_DAITEX_LIBRARY_HPP
#define DAI_DAITEX_LIBRARY_HPP

#include "graph.hpp"

namespace daitex {

struct Template {
    const char *name;
    const char *help;
    const char *text;       /* a complete .daitex file */
};

const std::vector<Template> &templates();
const Template              *find_template(const std::string &name);

/* A texture by reference, the way recipes and commands name one: a path ending
 * in .daitex (relative to `base_dir`), or the name of a template. */
bool load_reference(const std::string &ref, const std::string &base_dir, Graph *g, std::string *err);

} // namespace daitex

#endif
