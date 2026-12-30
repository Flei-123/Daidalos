// A thing of the scene split into its connected bodies (a tube, a cushion, a
// post), and the questions the rules ask about such a body.
#ifndef DAI_AGENT_CHECK_SOLIDS_HPP
#define DAI_AGENT_CHECK_SOLIDS_HPP

#include "model_file.hpp"

#include "../../modelling/layers.hpp"

#include <memory>

namespace daicheck {

struct Bounds {
    V3 lo{ 1e30, 1e30, 1e30 }, hi{ -1e30, -1e30, -1e30 };

    void take(const V3 &p);
    void take(const Bounds &other);
    bool meets(const Bounds &other, double margin) const;
    V3 centre() const { return daimodel::mul(daimodel::add(lo, hi), 0.5); }
    V3 size() const { return daimodel::sub(hi, lo); }
};

struct Sample {
    V3 point, normal;
    double area = 0;               // the surface this sample stands for
};

class Solid {
public:
    Solid(TriMesh mesh, std::string material);

    const TriMesh &mesh() const { return mesh_; }
    const std::string &material() const { return material_; }
    const Bounds &bounds() const { return bounds_; }
    double area() const { return area_; }

    const daimodel::Bvh &bvh() const;
    const std::vector<Sample> &samples() const;
    // Ray parity, majority of three directions; open cloth gives no promise.
    bool inside(V3 p) const;
    double distance(V3 p, double limit) const;
    V3 nearest_normal(V3 p) const;
    // Distance from p along dir to the last surface, 0 when there is none.
    double way_out(V3 p, V3 dir, double limit) const;

private:
    TriMesh mesh_;
    std::string material_;
    Bounds bounds_;
    double area_ = 0;
    mutable std::unique_ptr<daimodel::Bvh> bvh_;
    mutable std::vector<Sample> samples_;
};

// The connected bodies of the parts of one model.
std::vector<std::unique_ptr<Solid>> solids_of(const std::vector<daimodel::NamedMesh> &parts);

V3 triangle_normal(const TriMesh &m, size_t triangle);

}  // namespace daicheck

#endif
