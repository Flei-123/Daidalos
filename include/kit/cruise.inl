/* kit.cruise: a large body that swims (or flies) along points or after a node, turning
 * no faster than its size allows (docs/FIGURES.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var bodies = {};

    function point(v) { return typeof v === "number" || v.__n !== undefined ? node.getPos(+v) : v; }

    // The shorter way round from angle a to angle b, at most `most`.
    function toward(a, b, most) {
        var d = Math.atan2(Math.sin(b - a), Math.cos(b - a));
        return a + kit.clamp(d, -most, most);
    }

    function aim(n, s, o) {
        if (o.target) return point(o.target);
        if (!o.path.length) return null;
        var goal = point(o.path[s.leg % o.path.length]), p = node.getPos(+n);
        if (Math.hypot(goal[0] - p[0], goal[1] - p[1], goal[2] - p[2]) < o.reach) s.leg++;
        return !o.loop && s.leg >= o.path.length ? null : point(o.path[s.leg % o.path.length]);
    }

    // options: path [points], loop, target (node or point, instead of the path), speed,
    // turn (rad/s), reach (m), wave (rad the body sways), beat (Hz). The node's -Z leads.
    kit.cruise = function (n, options) {
        var o = kit.options(options, { path: [], loop: true, target: null, speed: 3, turn: 0.6,
                                       reach: 2, wave: 0.05, beat: 0.5 });
        var s = bodies[+n] || (bodies[+n] = { leg: 0, yaw: null, pitch: 0, time: 0 });
        var p = node.getPos(+n), goal = aim(n, s, o);
        if (s.yaw === null) {
            var q = node.getRot(+n), ahead = kit.rotated(q, [0, 0, -1]);
            s.yaw = Math.atan2(-ahead[0], -ahead[2]);
        }
        if (!goal) return { leg: s.leg, done: true };
        var x = goal[0] - p[0], y = goal[1] - p[1], z = goal[2] - p[2], flat = Math.hypot(x, z);
        s.yaw = toward(s.yaw, Math.atan2(-x, -z), o.turn * state.dt);
        s.pitch = toward(s.pitch, Math.atan2(y, flat), o.turn * state.dt);
        s.time += state.dt;
        var step = Math.min(o.speed * state.dt, Math.hypot(flat, y)), level = Math.cos(s.pitch);
        node.setPos(+n, p[0] - Math.sin(s.yaw) * level * step, p[1] + Math.sin(s.pitch) * step,
                    p[2] - Math.cos(s.yaw) * level * step);
        var sway = s.yaw + o.wave * Math.sin(s.time * o.beat * 2 * Math.PI);
        var cy = Math.cos(sway / 2), sy = Math.sin(sway / 2), cp = Math.cos(s.pitch / 2), sp = Math.sin(s.pitch / 2);
        node.setRot(+n, cy * sp, sy * cp, -sy * sp, cy * cp);
        return { leg: s.leg, done: false };
    };
})();
)JS"
