#include "chain.hpp"

namespace daicad {
namespace {

const double JOINED = 1e-6;

bool meets(P2 a, P2 b) { return length2(a - b) < JOINED; }

Segment reversed(Segment s) {
    Loop one{ s };
    reverse(one);
    return one[0];
}

}  // namespace

bool chain_loops(std::vector<Segment> left, std::vector<Loop> &out, std::string *error) {
    while (!left.empty()) {
        Loop loop{ left.back() };
        left.pop_back();
        while (!meets(loop.back().b, loop.front().a)) {
            const P2 end = loop.back().b;
            size_t found = left.size();
            int candidates = 0;
            for (size_t i = 0; i < left.size(); ++i)
                if (meets(left[i].a, end) || meets(left[i].b, end)) { found = i; ++candidates; }
            const std::string at = "[" + std::to_string(end.x) + ", " + std::to_string(end.y) + "]";
            if (candidates != 1) {
                *error = candidates ? "more than two edges meet at " + at : "the sketch is open at " + at;
                return false;
            }
            Segment next = left[found];
            if (!meets(next.a, end)) next = reversed(next);
            next.a = end;       /* shared ends are exactly the same point from here on */
            loop.push_back(next);
            left.erase(left.begin() + (long)found);
        }
        loop.back().b = loop.front().a;
        out.push_back(loop);
    }
    return true;
}

}  // namespace daicad
