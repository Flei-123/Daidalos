// The creatures of src/creature/ as scripts call them: `__creatures`, whose
// functions the prelude hands on as kit.sees, kit.goTo, kit.enemy ...
// docs/GAME_API.md documents their options.
#include "dai_script_internal.hpp"

#include "nav/way_kinds.hpp"

namespace {

using namespace daicreature;

World world_of(const dai_script *s) { return World(s->nodes, s->play, s->game, s->store); }

struct Property {                       // a property of a script object while in scope
    JSContext *ctx;
    JSValue value;
    Property(JSContext *c, JSValueConst object, const char *name)
        : ctx(c), value(JS_IsObject(object) ? JS_GetProperty(c, object, atom_of(c, name)) : JS_UNDEFINED) {}
    Property(JSContext *c, JSValueConst list, uint32_t index) : ctx(c), value(JS_GetPropertyUint32(c, list, index)) {}
    ~Property() { JS_FreeValue(ctx, value); }
    Property(const Property &) = delete;
    Property &operator=(const Property &) = delete;
    bool given() const { return !JS_IsUndefined(value); }
    double number() const { return num(ctx, value); }
};

struct Option {
    const char *name;
    double *value;                      // holds the default
};

void read_options(JSContext *ctx, JSValueConst given, std::initializer_list<Option> options) {
    for (const Option &option : options) {
        const Property property(ctx, given, option.name);
        if (property.given()) *option.value = property.number();
    }
}

// [x, y, z], or where a node is. False with an exception pending.
bool point_of(JSContext *ctx, JSValueConst v, Point *out) {
    const World world = world_of(self_of(ctx));
    if (JS_IsNumber(v)) { *out = world.position(num(ctx, v)); return true; }
    if (!JS_IsObject(v)) {
        JS_ThrowTypeError(ctx, "kit: expected a node or [x, y, z]");
        return false;
    }
    const Property node(ctx, v, "__n");
    if (node.given()) { *out = world.position(node.number()); return true; }
    *out = { Property(ctx, v, 0u).number(), Property(ctx, v, 1u).number(), Property(ctx, v, 2u).number() };
    return true;
}

JSValue point_value(JSContext *ctx, Point p) {
    JSValue list = JS_NewArray(ctx);
    const double xyz[3] = { p.x, p.y, p.z };
    for (uint32_t i = 0; i < 3; ++i) JS_SetPropertyUint32(ctx, list, i, JS_NewFloat64(ctx, xyz[i]));
    return list;
}

uint32_t ways_of(JSContext *ctx, JSValueConst options) {
    const Property can(ctx, options, "can");
    if (!JS_IsObject(can.value)) return 0;
    uint32_t mask = 0;
    const uint32_t count = (uint32_t)Property(ctx, can.value, "length").number();
    for (uint32_t i = 0; i < count; ++i) {
        const int kind = dainav::way_kind(str(ctx, Property(ctx, can.value, i).value).c_str());
        if (kind >= 0) mask |= 1u << kind;
    }
    return mask;
}

// What the node is doing on its way: { kind, posture, leg }, or null while it walks.
JSValue js_way(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    dai_script *s = self_of(ctx);
    const auto trip = s->creatures.trips.find((uint32_t)num(ctx, argv[0]));
    if (trip == s->creatures.trips.end() || !trip->second.crossing.link) return JS_NULL;
    const dainav::WayKind &kind = dainav::kWayKinds[trip->second.crossing.kind];
    JSValue out = JS_NewObject(ctx);
    JS_SetProperty(ctx, out, atom_of(ctx, "kind"), JS_NewString(ctx, kind.name));
    JS_SetProperty(ctx, out, atom_of(ctx, "posture"), JS_NewString(ctx, kind.posture));
    JS_SetProperty(ctx, out, atom_of(ctx, "leg"), JS_NewInt32(ctx, (int)trip->second.crossing.leg));
    JS_SetProperty(ctx, out, atom_of(ctx, "to"), point_value(ctx, trip->second.crossing.points.back()));
    return out;
}

// sees(viewer, target, options)
JSValue js_sees(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    View view;
    read_options(ctx, argv[2], { { "range", &view.range }, { "fov", &view.fov }, { "eyes", &view.eyes },
                                 { "top", &view.top }, { "near", &view.near } });
    return JS_NewBool(ctx, sees(world_of(self_of(ctx)), num(ctx, argv[0]), num(ctx, argv[1]), view));
}

// posture(node, top, hidden)
JSValue js_posture(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    const World world = world_of(self_of(ctx));
    const double node = num(ctx, argv[0]);
    Posture posture;
    posture.top = num(ctx, argv[1]);
    posture.hidden = JS_ToBool(ctx, argv[2]) > 0;
    const Posture before = posture_of(world, node);
    if (before.top != posture.top || before.hidden != posture.hidden) take_posture(world, node, posture);
    return JS_UNDEFINED;
}

// noise(at, radius, kind)
JSValue js_noise(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    Noise noise;
    if (!point_of(ctx, argv[0], &noise.at)) return JS_EXCEPTION;
    const Property maker(ctx, argv[0], "__n");
    noise.by = JS_IsNumber(argv[0]) ? num(ctx, argv[0]) : maker.given() ? maker.number() : 0;
    noise.radius = num(ctx, argv[1]);
    noise.kind = JS_ToBool(ctx, argv[2]) ? str(ctx, argv[2]) : "noise";
    make_noise(world_of(self_of(ctx)), noise);
    return JS_UNDEFINED;
}

// hears(listener, ear, options): the loudest new noise or null; `ear` keeps what was heard
JSValue js_hears(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    Hearing how;
    read_options(ctx, argv[2], { { "hearing", &how.hearing }, { "muffle", &how.muffle }, { "eyes", &how.eyes } });
    double ear = 0;
    read_options(ctx, argv[1], { { "seq", &ear } });
    Noise noise;
    const bool heard = hears(world_of(self_of(ctx)), num(ctx, argv[0]), &ear, how, &noise);
    if (JS_IsObject(argv[1])) JS_SetProperty(ctx, argv[1], atom_of(ctx, "seq"), JS_NewFloat64(ctx, ear));
    if (!heard) return JS_NULL;
    JSValue out = JS_NewObject(ctx);
    JS_SetProperty(ctx, out, atom_of(ctx, "seq"), JS_NewFloat64(ctx, noise.seq));
    JS_SetProperty(ctx, out, atom_of(ctx, "tick"), JS_NewFloat64(ctx, noise.tick));
    JS_SetProperty(ctx, out, atom_of(ctx, "at"), point_value(ctx, noise.at));
    JS_SetProperty(ctx, out, atom_of(ctx, "radius"), JS_NewFloat64(ctx, noise.radius));
    JS_SetProperty(ctx, out, atom_of(ctx, "kind"), JS_NewStringLen(ctx, noise.kind.data(), noise.kind.size()));
    JS_SetProperty(ctx, out, atom_of(ctx, "by"), JS_NewFloat64(ctx, noise.by));
    return out;
}

// { speed, reach, can: ["ladder", ...], height }
void read_pace(JSContext *ctx, JSValueConst given, Pace *pace) {
    read_options(ctx, given, { { "speed", &pace->speed }, { "reach", &pace->reach }, { "height", &pace->height } });
    pace->can = ways_of(ctx, given);
    pace->dt = dai_script_get_number(self_of(ctx), "dt", pace->dt);
}

// goTo(node, target, options)
JSValue js_go_to(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    dai_script *s = self_of(ctx);
    Point goal;
    if (!point_of(ctx, argv[1], &goal)) return JS_EXCEPTION;
    Pace pace;
    read_pace(ctx, argv[2], &pace);
    const double node = num(ctx, argv[0]);
    static const char *const names[] = { "going", "there", "blocked" };
    return JS_NewString(ctx, names[(int)go_to(world_of(s), &s->creatures.trips[(uint32_t)node], node, goal, pace)]);
}

JSValue js_halt(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    halt(world_of(self_of(ctx)), num(ctx, argv[0]));
    return JS_UNDEFINED;
}

void read_temper(JSContext *ctx, JSValueConst given, Temper *t) {
    read_options(ctx, given, {
        { "speed", &t->speed }, { "chaseSpeed", &t->chase_speed }, { "reach", &t->reach },
        { "sight", &t->sight }, { "fov", &t->fov }, { "eyes", &t->eyes }, { "near", &t->near },
        { "hearing", &t->hearing }, { "notice", &t->notice }, { "memory", &t->memory },
        { "lookTime", &t->look_time }, { "searchTime", &t->search_time } });
}

// enemy(node, options)
JSValue js_enemy(JSContext *ctx, JSValueConst, int, JSValueConst *argv) {
    dai_script *s = self_of(ctx);
    const Property target(ctx, argv[1], "target"), route(ctx, argv[1], "route");
    Orders orders;
    if (target.given()) orders.target = target.number();
    if (JS_IsObject(route.value)) orders.route_points = (size_t)Property(ctx, route.value, "length").number();
    bool bad_route = false;
    orders.route = [&](size_t leg) {
        Point point;
        if (!point_of(ctx, Property(ctx, route.value, (uint32_t)leg).value, &point)) bad_route = true;
        return point;
    };
    read_temper(ctx, argv[1], &orders.temper);
    orders.dt = dai_script_get_number(s, "dt", 0);
    orders.ways.can = ways_of(ctx, argv[1]);
    orders.ways.height = Property(ctx, argv[1], "height").given() ? Property(ctx, argv[1], "height").number() : 0;
    const Outcome outcome = think(world_of(s), &s->creatures, num(ctx, argv[0]), orders);
    if (bad_route) return JS_EXCEPTION;
    const Brain &brain = *outcome.brain;
    JSValue out = JS_NewObject(ctx);
    JS_SetProperty(ctx, out, atom_of(ctx, "state"), JS_NewString(ctx, mood_name(brain.mood)));
    JS_SetProperty(ctx, out, atom_of(ctx, "changed"), JS_NewBool(ctx, outcome.changed));
    JS_SetProperty(ctx, out, atom_of(ctx, "sees"), JS_NewBool(ctx, outcome.sees));
    JS_SetProperty(ctx, out, atom_of(ctx, "spot"), brain.has_spot ? point_value(ctx, brain.spot) : JS_NULL);
    JS_SetProperty(ctx, out, atom_of(ctx, "reached"), JS_NewBool(ctx, outcome.reached));
    return out;
}

}  // namespace

void install_creatures(JSContext *ctx, JSValue global) {
    // The counts matter: QuickJS fills missing arguments up to them.
    static const struct { const char *name; JSCFunction *run; int count; } FUNCTIONS[] = {
        { "sees", js_sees, 3 },  { "noise", js_noise, 3 }, { "hears", js_hears, 3 },
        { "goTo", js_go_to, 3 }, { "halt", js_halt, 1 },   { "enemy", js_enemy, 2 },
        { "posture", js_posture, 3 }, { "way", js_way, 1 },
    };
    JSValue creatures = JS_NewObject(ctx);
    for (const auto &f : FUNCTIONS)
        JS_SetPropertyStr(ctx, creatures, f.name, JS_NewCFunction(ctx, f.run, f.name, f.count));
    JS_SetPropertyStr(ctx, global, "__creatures", creatures);
}
