// Trails that water leaves: they start under joints and edges, follow the surface down,
// stray a little, and get thinner and paler until they end.
#ifndef DAI_MODELLING_RUNS_HPP
#define DAI_MODELLING_RUNS_HPP

#include "mesh.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace daimodel {

class Form;

/* Some places get more, some none: 1 on average, 1 - uneven..1 + uneven. Runs and what they come
 * from ask the same, so that a trail hangs under the rust it is washed out of. */
struct Luck {
    double   uneven = 0, patch = 0.5;     /* 0..1; metres of such a place */
    uint32_t seed = 1;
    double at(V3 p) const;
};

struct RunStyle {
    double   length = 0.5;        /* metres, of the longest          */
    double   width = 0.02;        /* metres, of the widest           */
    double   spacing = 0.03;      /* metres between two beginnings   */
    double   wander = 0.15;       /* how far they stray, 0..1        */
    uint32_t seed = 1;
    Luck     luck;

    bool operator<(const RunStyle &o) const;
};

/* A place under a joint or an edge where water lets go. */
struct Spring {
    V3   p, normal;
    bool joint = false;
};

/* Those of a whole model, many more than any style needs. Slow: once for all styles. */
std::vector<Spring> find_springs(const Form &form);

class Runs {
public:
    Runs(const Form &form, const std::vector<Spring> &springs, const RunStyle &style);

    double strength(V3 p, V3 normal) const;      /* 0..1 */
    size_t count() const { return count_; }

private:
    struct Piece {
        V3     a, b, normal;
        double width = 0, from = 0, to = 0;      /* half the width; strength at a and b */
    };
    void trace(const Form &form, const RunStyle &style, V3 at, V3 normal, uint32_t seed);
    void file(const Piece &piece);

    std::vector<Piece>                                  pieces_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
    size_t                                              count_ = 0;
};

} // namespace daimodel

#endif
