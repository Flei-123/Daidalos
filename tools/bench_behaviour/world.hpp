// The smallest host of include/dai_native.h a behaviour needs: a table of
// objects with a position and a velocity on x.
#pragma once
#include <dai_native.h>

namespace bench {

const int OBJECTS = 1000;

struct World {
    double x[OBJECTS];
    double speed[OBJECTS];
    void reset();
    double sum() const;                       // identical for identical behaviour
    double get(int entity, const char *prop) const;
    void set(int entity, const char *prop, double value);
};

extern World world;
dai_native_api make_api();

}  // namespace bench
