// Files parts and assemblies are written to. STEP carries the exact faces, STL and GLB triangles.
#ifndef DAI_CAD_EXPORT_HPP
#define DAI_CAD_EXPORT_HPP

#include "../assembly.hpp"

namespace daicad {

bool write_step(const Part &part, const std::string &path, std::string *error);
bool write_step(const Assembly &assembly, const std::string &path, std::string *error);
/* Binary, millimetres. */
bool write_stl(const Part &part, const std::string &path, std::string *error);
/* For looking at it in the engine: Y up. 0.001 is life size; small parts are
 * blown up to be photographed. */
const double LIFE_SIZE = 0.001;
bool write_part_glb(const Part &part, const std::string &path, double metres_per_mm, std::string *error);
/* One node per occurrence, nested and named as in the assembly. */
bool write_glb(const Assembly &assembly, const std::string &path, double metres_per_mm, std::string *error);

/* Writes through a temporary file, so a failed export leaves no half of one. */
bool write_file(const std::string &path, const std::string &bytes, std::string *error);
/* The extension in lower case, without its dot. */
std::string file_kind(const std::string &path);

}  // namespace daicad

#endif
