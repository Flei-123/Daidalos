#include "creature/world.hpp"

namespace daicreature {

Point World::position(double node) const {
    double p[3] = { 0, 0, 0 };
    if (nodes_.get_pos) nodes_.get_pos(node, p, nodes_.user);
    return { p[0], p[1], p[2] };
}

Point World::facing(double node) const {
    double q[4] = { 0, 0, 0, 1 };
    if (nodes_.get_rot) nodes_.get_rot(node, q, nodes_.user);
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    return { -2 * (x * z + w * y), -2 * (y * z - w * x), -(1 - 2 * (x * x + y * y)) };
}

void World::turn(double node, double yaw) const {
    const double q[4] = { 0, std::sin(yaw / 2), 0, std::cos(yaw / 2) };
    if (nodes_.set_rot) nodes_.set_rot(node, q, nodes_.user);
}

Point World::velocity(double node) const {
    double v[3] = { 0, 0, 0 };
    if (play_.get_vel) play_.get_vel(node, v, play_.user);
    return { v[0], v[1], v[2] };
}

void World::set_velocity(double node, Point v) const {
    const double xyz[3] = { v.x, v.y, v.z };
    if (play_.set_vel) play_.set_vel(node, xyz, play_.user);
}

bool World::grounded(double node) const { return play_.grounded && play_.grounded(node, play_.user); }

double World::tick() const { return game_.call ? game_.call("tick", "", nullptr, 0, game_.user) : 0; }

bool World::raycast(Point from, Point direction, double distance, std::initializer_list<double> ignored,
                    Point *hit) const {
    if (!game_.list) return false;
    const double skip_sensors = 1;
    double values[16] = { from.x, from.y, from.z, direction.x, direction.y, direction.z, distance, skip_sensors };
    int count = 8, size = 0;
    for (double node : ignored) values[count++] = node;
    const double *answer = game_.list("raycast", "", values, count, &size, game_.user);
    if (size <= 0) return false;
    if (hit) *hit = { answer[2], answer[3], answer[4] };
    return true;
}

bool World::path(Point from, Point to, uint32_t can, double height, double walker,
                 std::vector<Step> *steps, bool *complete, bool *moving) const {
    steps->clear();
    if (!game_.list) return false;
    const double values[9] = { from.x, from.y, from.z, to.x, to.y, to.z, (double)can, height, walker };
    int size = 0;
    const double *answer = game_.list("way.route", "", values, 9, &size, game_.user);
    if (size < 2) return false;
    *complete = answer[0] == 1;
    *moving = answer[1] == 1;
    for (int i = 2; i + 3 < size; i += 4)
        steps->push_back({ { answer[i], answer[i + 1], answer[i + 2] }, (int)answer[i + 3] });
    return true;
}

bool World::way(double node, int *kind, double *lift, std::vector<Point> *points) const {
    points->clear();
    if (!game_.list) return false;
    int size = 0;
    const double *answer = game_.list("way.get", "", &node, 1, &size, game_.user);
    if (size < 8) return false;
    *kind = (int)answer[0];
    *lift = answer[1];
    for (int i = 2; i + 2 < size; i += 3) points->push_back({ answer[i], answer[i + 1], answer[i + 2] });
    return true;
}

double World::stands(double node) const {
    if (!game_.list) return 0;
    int size = 0;
    const double *answer = game_.list("way.stands", "", &node, 1, &size, game_.user);
    return size > 0 ? answer[0] : 0;
}

void World::set_position(double node, Point p) const {
    const double xyz[3] = { p.x, p.y, p.z };
    if (nodes_.set_pos) nodes_.set_pos(node, xyz, nodes_.user);
}

bool World::nearest_ground(Point to, Point *found) const {
    if (!game_.list) return false;
    const double values[3] = { to.x, to.y, to.z };
    int size = 0;
    const double *answer = game_.list("nav.nearest", "", values, 3, &size, game_.user);
    if (size < 3) return false;
    *found = { answer[0], answer[1], answer[2] };
    return true;
}

std::string World::shared(const char *key) const {
    if (!store_.read) return "";
    char small[1024];
    const int size = store_.read(key, small, sizeof(small), store_.user);
    if (size <= 0) return "";
    if ((size_t)size <= sizeof(small)) return std::string(small, (size_t)size);
    std::string text((size_t)size, '\0');
    return store_.read(key, &text[0], text.size(), store_.user) == size ? text : "";
}

void World::share(const char *key, const std::string &text) const {
    if (store_.write) store_.write(key, text.data(), text.size(), store_.user);
}

}  // namespace daicreature
