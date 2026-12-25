// What a point sees: the scene's triangles, its lamps, its glowing surfaces and
// the sky.
#ifndef DAI_LIGHT_TRACER_HPP
#define DAI_LIGHT_TRACER_HPP

#include "../../modelling/bvh.hpp"
#include "light_points.hpp"

namespace dailight {

/* Light arriving at a point and, weighted by brightness, where it came from. */
struct Arriving {
    Rgb light;
    V3  from = v3(0, 0, 0);
    void add_from(const Rgb &c, V3 dir) {
        light += c;
        from = add(from, mul(dir, brightness(c)));
    }
    void add_all(const Arriving &o) {
        light += o.light;
        from = add(from, o.from);
    }
    void scale(float k) {
        light = light * k;
        from = mul(from, k);
    }
};

struct Glimpse {
    Rgb  light;
    bool inside = false;        /* looks at the back of a surface: the eye is in a wall */
};

class Tracer {
public:
    Tracer(const BakeScene &scene, const LightPoints &points);
    Tracer(const Tracer &) = delete;

    /* The sun and the lamps the renderer draws itself. Only their echo is baked. */
    Arriving live_light(const LightPoint &p, uint32_t seed) const;
    /* Lamps and glowing surfaces the light map has to carry alone. */
    Arriving baked_light(const LightPoint &p, uint32_t seed) const;
    /* Glowing surfaces as seen from the air, per steradian over a full turn. */
    Arriving glow_in_air(V3 at, uint32_t seed) const;

    /* Along a ray: the sky, or what the surface there sends back according to
     * `leaving` (one entry per point). Glowing is not in it, see above. */
    Glimpse look(V3 from, V3 dir, const std::vector<Rgb> &leaving) const;

    size_t triangle_count() const { return mesh_.triangle_count(); }
    const Rgb &albedo_at(size_t point) const { return scene_.objects[object_of_point_[point]].albedo; }

private:
    struct Emitter {
        V3 a, ab, ac, normal;
        Rgb light;
        double until = 0;       /* running total of area times brightness */
    };
    struct EmitterSample { V3 at, normal; Rgb light; };

    void add_emitters(const BakeObject &o, size_t first_triangle);
    /* Even over the light given off; a sample stands for `glow_total_` of it. */
    EmitterSample sample_emitter(double pick, double u, double v) const;
    Arriving lamp(const BakeLamp &l, const LightPoint &p, V3 from) const;
    Arriving soft_lamp(const BakeLamp &l, const LightPoint &p, uint32_t seed) const;

    const BakeScene &scene_;
    const LightPoints &points_;
    daimodel::TriMesh mesh_;
    std::vector<uint32_t> object_of_triangle_, object_of_point_;
    std::vector<size_t> first_triangle_;        /* per object */
    std::vector<Emitter> emitters_;
    double glow_total_ = 0;
    daimodel::Bvh bvh_;                         /* last: it is built from mesh_ */
};

/* Just off the surface, so that a ray does not find the triangle it starts on. */
inline V3 lifted(const LightPoint &p) { return add(p.position, mul(p.face, 1e-3)); }

} // namespace dailight

#endif
