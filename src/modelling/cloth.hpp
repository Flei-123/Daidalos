// Cloth: points held together by threads, moved until they lie still. Wrinkles
// are not drawn, they come from cloth that is longer than the place it has.
#ifndef DAI_MODELLING_CLOTH_HPP
#define DAI_MODELLING_CLOTH_HPP

#include "mesh.hpp"

namespace daimodel {

class Bvh;

struct Thread {
    uint32_t a, b;
    double   rest;        /* metres */
    double   pull;        /* 0..1, how much of a stretch one pass takes back */
    double   push;        /* the same when it is too short: cloth gives way  */
};

struct Cloth {
    std::vector<V3>       pos;
    std::vector<uint8_t>  pinned;   /* one per point, 1 = never moves      */
    std::vector<Thread>   threads;
    std::vector<uint32_t> idx;      /* triangles, outward: air presses here */
};

struct Settling {
    int        steps = 240, passes = 12;
    double     gravity = 9.81;      /* m/s^2, downward                       */
    double     volume = 0;          /* m^3 the filling wants, 0 = no filling */
    const Bvh *body = nullptr;      /* what it comes to lie on, or null      */
    double     gap = 0.004;         /* metres it stays off that body         */
    bool       has_floor = false;
    double     floor = 0;           /* height nothing sinks below            */
};

void settle(Cloth &cloth, const Settling &how);

} // namespace daimodel

#endif
