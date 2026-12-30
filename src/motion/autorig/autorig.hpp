// A skeleton and skin weights for a .glb that has none.
#ifndef DAI_MOTION_AUTORIG_HPP
#define DAI_MOTION_AUTORIG_HPP

#include "../../modelling/mesh.hpp"
#include "../../modelling/skeleton.hpp"

#include <string>
#include <vector>

namespace daimotion {
namespace autorig {

enum class Kind { AUTO, BIPED, QUADRUPED };

struct Options {
    Kind   kind = Kind::AUTO;
    bool   yaw_given = false;   /* false: read the facing from the shape */
    double yaw_deg = 0;         /* turn of the figure's forward axis from +Z towards +X */
};

/* How a model stands in its file. */
struct Stance {
    Kind   kind = Kind::BIPED;
    double yaw_deg = 0;
};

struct Rigged {
    Kind               kind = Kind::BIPED;
    daimodel::Skeleton skeleton;
    double             yaw_deg = 0;
    size_t             vertices = 0;
};

/* `in` and `out` may be the same file. An existing skin is replaced. */
bool rig_glb(const std::string &in, const std::string &out, const Options &options, Rigged &report, std::string *err);

/* `body` is welded triangles in metres, Y up, looking along +Z. */
bool fit_biped(const daimodel::TriMesh &body, daimodel::Skeleton &out, std::string *err);
bool fit_quadruped(const daimodel::TriMesh &body, daimodel::Skeleton &out, std::string *err);
/* `body` is any triangle mesh, Y up. */
Stance stance_of(const daimodel::TriMesh &body);

/* Fills body.skin; loose small pieces stay rigid. */
void weigh(daimodel::TriMesh &body, const daimodel::Skeleton &skeleton);

} // namespace autorig
} // namespace daimotion

#endif
