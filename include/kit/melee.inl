/* kit.melee: an attacker that leaps at its target, clings on and is thrown off by
 * hammering a key; kit.hitZone: where a body was hit (docs/FIGURES.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var fights = {};

    function enter(f, state) { f.state = state; f.time = 0; }

    function leap(n, f, o) {
        var t = Math.min(f.time / f.duration, 1), to = node.getPos(+o.target);
        var p = [0, 1, 2].map(function (i) { return f.from[i] + (to[i] + o.hold[i] - f.from[i]) * t; });
        p[1] += o.arc * Math.sin(Math.PI * t);
        body.setVel(+n, 0, 0, 0);
        node.setPos(+n, p[0], p[1], p[2]);
        return t >= 1;
    }

    function struggle(f, o) {
        var down = !!input.key(o.key);
        if (down && !f.down) f.meter += o.gain;
        f.down = down;
        f.meter = Math.max(0, f.meter - o.drain * state.dt);
        return f.meter >= 1;
    }

    // The target sits relative to the attacker while it is held, so the attacker is pinned to
    // where the grip closed: following the target would feed back into itself and drift.
    function cling(n, f) {
        body.setVel(+n, 0, 0, 0);
        node.setPos(+n, f.grip[0], f.grip[1], f.grip[2]);
        node.setRot(+n, f.turn[0], f.turn[1], f.turn[2], f.turn[3]);
    }

    function throwOff(n, o) {
        var a = node.getPos(+n), b = node.getPos(+o.target);
        var x = a[0] - b[0], z = a[2] - b[2], d = Math.sqrt(x * x + z * z) || 1;
        kit.letGo();
        body.setVel(+n, x / d * o.throwSpeed, o.throwSpeed * 0.5, z / d * o.throwSpeed);
    }

    var STATES = {
        ready: function (n, f, o) {
            var a = node.getPos(+n), b = node.getPos(+o.target);
            var d = Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
            if (d > o.range || !o.armed) return;
            f.from = a;
            f.duration = Math.max(d / o.speed, 0.15);
            enter(f, "leaping");
        },
        leaping: function (n, f, o) {
            if (!leap(n, f, o)) return;
            f.meter = 0;
            var at = node.getPos(+o.target), q = node.getRot(+n), back = [-q[0], -q[1], -q[2], q[3]];
            f.turn = q;
            f.grip = [at[0] + o.hold[0], at[1] + o.hold[1], at[2] + o.hold[2]];
            kit.hold(+n, { seat: kit.rotated(back, [-o.hold[0], -o.hold[1], -o.hold[2]]), exit: at });
            enter(f, "holding");
        },
        holding: function (n, f, o) {
            cling(n, f);
            if (struggle(f, o)) { throwOff(n, o); enter(f, "thrown"); }
            else if (o.limit > 0 && f.time >= o.limit) { kit.letGo(); f.lost = true; enter(f, "thrown"); }
        },
        thrown: function (n, f, o) {
            if (f.time >= o.stun) { f.lost = false; enter(f, "ready"); }
        }
    };

    // options: target, armed, range, speed, arc, hold [x, y, z] from the target's origin, key,
    // gain per press, drain per second, limit (s until it has won, 0 = never), throwSpeed, stun
    kit.melee = function (n, options) {
        var o = kit.options(options, { target: 0, armed: true, range: 2, speed: 6, arc: 0.6,
                                       hold: [0, 0.4, -0.45], key: "space", gain: 0.14, drain: 0.35,
                                       limit: 8, throwSpeed: 4, stun: 3 });
        var f = fights[+n] || (fights[+n] = { state: "ready", time: 0, meter: 0, down: false, lost: false });
        f.time += state.dt;
        if (o.target) STATES[f.state](n, f, o);
        return { state: f.state, meter: f.meter, lost: f.lost, time: f.time };
    };

    // zones: [{name, at: [x, y, z] from the node's origin, turning with it, radius, factor}].
    // The nearest zone that holds the point, or null.
    kit.hitZone = function (n, point, zones) {
        var p = node.getPos(+n), q = node.getRot(+n), best = null, near = Infinity;
        zones.forEach(function (zone) {
            var r = kit.rotated(q, zone.at);
            var d = Math.hypot(point[0] - p[0] - r[0], point[1] - p[1] - r[1], point[2] - p[2] - r[2]);
            if (d <= zone.radius && d < near) { best = zone; near = d; }
        });
        return best;
    };
})();
)JS"
