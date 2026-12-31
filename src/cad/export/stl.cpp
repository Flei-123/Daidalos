#include "export.hpp"

#include <cstring>

namespace daicad {

bool write_stl(const Part &part, const std::string &path, std::string *error) {
    std::string out(80, '\0');
    std::memcpy(&out[0], "Daidalos CAD, millimetres", 25);
    const auto put = [&out](const void *data, size_t size) { out.append((const char *)data, size); };
    const uint32_t count = (uint32_t)part.mesh.triangles.size();
    put(&count, 4);
    for (const Triangle &t : part.mesh.triangles) {
        const V3 a = part.mesh.points[(size_t)t.v[0]], b = part.mesh.points[(size_t)t.v[1]],
                 c = part.mesh.points[(size_t)t.v[2]];
        for (const V3 &v : { normalise(cross(sub(b, a), sub(c, a))), a, b, c }) {
            const float f[3] = { (float)v.x, (float)v.y, (float)v.z };
            put(f, sizeof(f));
        }
        put("\0\0", 2);
    }
    return write_file(path, out, error);
}

}  // namespace daicad
