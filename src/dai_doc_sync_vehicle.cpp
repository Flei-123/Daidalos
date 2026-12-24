// The vehicle of a chassis node: described by the node and its wheel children.

#include "dai_doc_sync_internal.hpp"
#include "dai_vecmath.hpp"

#include <cmath>
#include <cstring>

using namespace daimath;

namespace daisync {
namespace {

struct Wheels {
    dai_entity entity[DAI_MAX_WHEELS];
    dai_quat   mounted[DAI_MAX_WHEELS];   // wheel rotation relative to the chassis
};

// The chassis body in the document: where the wheels are measured from.
struct Frame {
    dai_vec3 origin{};
    dai_quat inverse{ 0, 0, 0, 1 };

    dai_vec3 local(dai_vec3 world) const {
        return rotate(inverse, { world.x - origin.x, world.y - origin.y, world.z - origin.z });
    }
};

Frame chassis_frame(const dai_doc_sync *s, dai_node n, const dai_node_desc &r) {
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(s->doc, n, &position, &rotation, &scale);
    const dai_vec3 offset = rotate(rotation, mul(r.collider_center, scale));
    return { { position.x + offset.x, position.y + offset.y, position.z + offset.z }, conjugate(rotation) };
}

// A wheel node says where it rests; an unset size is taken from the node's own.
dai_wheel_desc wheel_desc(const dai_doc_sync *s, dai_node n, const dai_node_desc &r, const Frame &frame,
                          dai_quat *mounted) {
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(s->doc, n, &position, &rotation, &scale);
    *mounted = qmul(frame.inverse, rotation);

    dai_wheel_desc w{};
    w.position = frame.local(position);
    w.radius = r.wheel_radius > 0.0f ? r.wheel_radius : r.half_extent.x * std::fabs(scale.x);
    w.width = r.wheel_width > 0.0f ? r.wheel_width
            : r.shape == DAI_SHAPE_CYLINDER ? 2.0f * r.half_extent.y * std::fabs(scale.y) : 0.0f;
    w.max_steer = r.wheel_steer;
    w.driven = r.wheel_driven;
    w.handbrake = r.wheel_handbrake;
    return w;
}

dai_vehicle_desc describe(const dai_doc_sync *s, dai_node n, const Live &chassis, Wheels &wheels) {
    const dai_node_desc &r = chassis.built;
    dai_vehicle_desc d{};
    d.chassis = chassis.body;
    d.engine_torque = r.engine_torque;
    d.brake_torque = r.brake_torque;
    d.suspension_travel = r.suspension_travel;
    d.suspension_frequency = r.suspension_frequency;
    d.suspension_damping = r.suspension_damping;
    d.anti_roll = r.anti_roll;

    const Frame frame = chassis_frame(s, n, r);
    std::vector<dai_node> children(dai_doc_children(s->doc, n, nullptr, 0));
    if (!children.empty()) dai_doc_children(s->doc, n, children.data(), (uint32_t)children.size());
    for (dai_node child : children) {
        dai_node_desc c{};
        auto live = s->live.find(child);
        if (dai_doc_get(s->doc, child, &c) != DAI_OK || !c.wheel || c.disabled || live == s->live.end()) continue;
        if (d.wheel_count == DAI_MAX_WHEELS) break;
        wheels.entity[d.wheel_count] = live->second.entity;
        d.wheels[d.wheel_count] = wheel_desc(s, child, c, frame, &wheels.mounted[d.wheel_count]);
        ++d.wheel_count;
    }
    return d;
}

void release(dai_doc_sync *s, Live &chassis) {
    if (chassis.vehicle != DAI_INVALID_VEHICLE) dai_vehicle_destroy(s->world, chassis.vehicle);
    chassis.vehicle = DAI_INVALID_VEHICLE;
}

void sync_vehicle(dai_doc_sync *s, dai_node n, Live &chassis, bool fresh) {
    const bool wanted = chassis.built.vehicle && !chassis.built.disabled && chassis.body != DAI_INVALID_BODY;
    if (!wanted) return release(s, chassis);
    Wheels wheels{};
    const dai_vehicle_desc desc = describe(s, n, chassis, wheels);
    dai_vehicle_state state{};
    const bool current = dai_vehicle_get_state(s->world, chassis.vehicle, &state) == DAI_OK &&
                         std::memcmp(&desc, &chassis.vehicle_desc, sizeof(desc)) == 0;
    if (fresh || !current) {
        release(s, chassis);
        if (desc.wheel_count) chassis.vehicle = dai_vehicle_create(s->world, &desc);
        chassis.vehicle_desc = desc;
    }
    for (uint32_t i = 0; i < desc.wheel_count; ++i)
        dai_scene_follow_wheel(s->scene, wheels.entity[i], chassis.vehicle, desc.chassis, i, wheels.mounted[i]);
}

}  // namespace

void sync_vehicles(dai_doc_sync *s, bool fresh) {
    // In document order, so two runs create their vehicles identically.
    std::vector<dai_node> nodes(dai_doc_count(s->doc));
    if (!nodes.empty()) dai_doc_nodes(s->doc, nodes.data(), (uint32_t)nodes.size());
    for (dai_node n : nodes) {
        auto it = s->live.find(n);
        if (it != s->live.end()) sync_vehicle(s, n, it->second, fresh);
    }
}

}  // namespace daisync

extern "C" dai_vehicle dai_doc_sync_vehicle(const dai_doc_sync *s, dai_node n) {
    if (!s) return DAI_INVALID_VEHICLE;
    auto it = s->live.find(n);
    return it == s->live.end() ? DAI_INVALID_VEHICLE : it->second.vehicle;
}
