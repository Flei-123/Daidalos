/* kit.goTo: walking somewhere on foot. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var trips = {};
    var REPLAN_TICKS = 15;      // doors open and targets move
    var NEAR_WAYPOINT = 0.3;
    var STEP_HEIGHT = 0.12;     // higher than this needs a hop, a body does not climb

    function flat(a, b) { return Math.sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])); }

    function stop(n) {
        var v = body.getVel(+n);
        body.setVel(+n, 0, v[1], 0);
    }

    function plan(n, goal) {
        var t = trips[+n], now = game.tick();
        if (t && now - t.at < REPLAN_TICKS && flat(t.goal, goal) < 0.5) return t;
        var found = nav.path(n, goal);
        t = trips[+n] = { at: now, goal: goal, next: 0, complete: !found || found.complete,
                          points: found && found.points.length ? found.points : [goal] };
        return t;
    }

    // Vertical speed that carries a walker up the step in front of it.
    function climb(n, position, waypoint, vy) {
        if (flat(position, waypoint) > 0.9 || !body.grounded(+n)) return vy;
        var ground = physics.raycast(position, [0, -1, 0], 3, { ignore: n });
        var rise = ground ? waypoint[1] - ground.point[1] : 0;
        return rise > STEP_HEIGHT ? Math.max(vy, Math.sqrt(2 * 9.81 * (rise + 0.15))) : vy;
    }

    // One tick towards a node or point, around walls. "going", "there", or
    // "blocked": no way further than where it stands now.
    kit.goTo = function (n, target, opts) {
        var o = kit.options(opts, { speed: 2.5, reach: 0.4 });
        var goal = kit.point(target), position = node.getPos(+n);
        if (flat(position, goal) <= o.reach) { stop(n); return "there"; }
        var t = plan(n, goal);
        while (t.next < t.points.length - 1 && flat(position, t.points[t.next]) < NEAR_WAYPOINT) t.next++;
        var waypoint = t.points[t.next];
        if (!t.complete && t.next === t.points.length - 1 && flat(position, waypoint) < NEAR_WAYPOINT) {
            stop(n);
            return "blocked";
        }
        var x = waypoint[0] - position[0], z = waypoint[2] - position[2], length = Math.sqrt(x * x + z * z) || 1;
        var vy = climb(n, position, waypoint, body.getVel(+n)[1]);
        body.setVel(+n, x / length * o.speed, vy, z / length * o.speed);
        kit.turn(n, Math.atan2(-x, -z), 0);
        return "going";
    };
    kit.halt = stop;
})();
)JS"
