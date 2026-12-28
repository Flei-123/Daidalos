// What the shape of a model does to its surface: where parts meet, where it bends sharply,
// where water runs down. Rust, dirt and wet lie there instead of anywhere (mask.hpp, "worn").
#ifndef DAI_MODELLING_FORM_HPP
#define DAI_MODELLING_FORM_HPP

#include "bvh.hpp"
#include "runs.hpp"

#include <map>
#include <memory>

namespace daimodel {

const double kFar = 1e30;

/* One point of the surface. Metres, kFar where there is none within Form::kReach. */
struct Place {
    double joint = kFar;      /* to another body, or into an inner corner of this one */
    double edge = kFar;       /* to an outer edge                                     */
    double foot = kFar;       /* above the lowest point, in the lower quarter of the model */
    const Form *form = nullptr;
};

class Form {
public:
    static constexpr double kReach = 0.12;

    /* `mesh` is every solid body of the model and has to outlive this. */
    explicit Form(const TriMesh &mesh);

    Place at(V3 p, V3 normal) const;
    /* How wet from above, 0..1. Asking for a style the first time traces its runs, which
     * is not for several threads: see prepare(). */
    double run(const RunStyle &style, V3 p, V3 normal) const;
    void prepare(const RunStyle &style);

    /* For the runs: the surface next to p, or false. */
    bool surface(V3 p, double reach, V3 *point, V3 *normal) const;
    const TriMesh &mesh() const { return tree_.mesh(); }

private:
    Bvh                            tree_;
    std::vector<uint32_t>          body_;    /* per triangle: which connected body it is of */
    double                         lowest_ = 0, foot_ = 0;
    std::vector<Spring>            springs_;     /* found when the first style asks */
    bool                           searched_ = false;
    std::map<RunStyle, Runs>       runs_;
};

} // namespace daimodel

#endif
