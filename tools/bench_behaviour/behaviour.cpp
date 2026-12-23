// The bench behaviour in C++: move along x, turn round at the edges.
// USE_POSITION switches to the struct-passing calls Firn cannot make.
#include <dai_native.h>

static const double EDGE = 5.0;

DAI_BEHAVIOUR_FRAME(api, self, dt) {
    double speed = api->get_num(api, self, "transform.velocity.x", 0.0);
#ifdef USE_POSITION
    dai_nvec3 position = api->get_position(api, self);
    double x = position.x + speed * (double)dt;
#else
    double x = api->get_num(api, self, "transform.position.x", 0.0) + speed * (double)dt;
#endif
    if ((x > EDGE && speed > 0.0) || (x < -EDGE && speed < 0.0))
        api->set_num(api, self, "transform.velocity.x", -speed);
#ifdef USE_POSITION
    position.x = (float)x;
    api->set_position(api, self, position);
#else
    api->set_num(api, self, "transform.position.x", x);
#endif
}
