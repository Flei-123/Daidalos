#include "world.hpp"
#include <cstddef>
#include <cstring>

// behaviour.fi hard codes these offsets.
static_assert(offsetof(dai_native_api, get_num) == 160, "update API_GET_NUM in behaviour.fi");
static_assert(offsetof(dai_native_api, set_num) == 168, "update API_SET_NUM in behaviour.fi");

namespace bench {

World world;

void World::reset() {
    for (int i = 0; i < OBJECTS; ++i) {
        x[i] = (i % 100) * 0.1 - 5.0;
        speed[i] = 1.0 + (i % 7) * 0.5;
    }
}

double World::sum() const {
    double total = 0.0;
    for (int i = 0; i < OBJECTS; ++i) total += x[i] + speed[i] * 0.001;
    return total;
}

double World::get(int entity, const char *prop) const {
    if (!std::strcmp(prop, "transform.position.x")) return x[entity];
    if (!std::strcmp(prop, "transform.velocity.x")) return speed[entity];
    return 0.0;
}

void World::set(int entity, const char *prop, double value) {
    if (!std::strcmp(prop, "transform.position.x")) x[entity] = value;
    else if (!std::strcmp(prop, "transform.velocity.x")) speed[entity] = value;
}

static double api_get_num(const dai_native_api *, dai_nentity e, const char *prop, double) {
    return world.get((int)e, prop);
}
static void api_set_num(const dai_native_api *, dai_nentity e, const char *prop, double v) {
    world.set((int)e, prop, v);
}
static dai_nvec3 api_get_position(const dai_native_api *, dai_nentity e) {
    dai_nvec3 p = { (float)world.x[e], 0.0f, 0.0f };
    return p;
}
static void api_set_position(const dai_native_api *, dai_nentity e, dai_nvec3 p) {
    world.x[e] = p.x;
}

dai_native_api make_api() {
    dai_native_api api = {};
    api.abi = DAI_NATIVE_ABI;
    api.get_num = api_get_num;
    api.set_num = api_set_num;
    api.get_position = api_get_position;
    api.set_position = api_set_position;
    return api;
}

}  // namespace bench
