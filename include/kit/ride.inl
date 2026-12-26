/* kit.ride: a seat that takes the player along a track. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var rides = {};
    var GRAVITY = 9.81, SLOWEST = 0.4;     // of the set speed: friction never quite stops it

    // Catmull-Rom through stop i and i + 1, the ends repeated.
    function spline(stops, i, t) {
        var last = stops.length - 1, a = stops[Math.max(0, i - 1)], b = stops[i];
        var c = stops[Math.min(last, i + 1)], d = stops[Math.min(last, i + 2)], out = [];
        for (var k = 0; k < 3; k++)
            out.push(0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t +
                            (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t * t * t));
        return out;
    }
    function apart(a, b) {
        return Math.sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    }
    // Uphill the chain pulls at the set speed, downhill weight does.
    function speed(ride, o, height) {
        var free = o.speed * o.speed + 2 * GRAVITY * (ride.top - height);
        return o.fall ? Math.max(o.speed * SLOWEST, Math.sqrt(Math.max(0, free)) * o.fall + o.speed * (1 - o.fall)) : o.speed;
    }

    function advance(n, ride, o) {
        var here = spline(o.stops, ride.leg, ride.t);
        ride.top = Math.max(ride.top, here[1]);
        var far = Math.max(0.01, apart(o.stops[ride.leg], o.stops[ride.leg + 1]));
        ride.t += speed(ride, o, here[1]) * state.dt / far;
        if (ride.t >= 1) { ride.t -= 1; ride.leg++; }
        if (ride.leg >= o.stops.length - 1) return false;
        var next = spline(o.stops, ride.leg, ride.t), d = [next[0] - here[0], next[1] - here[1], next[2] - here[2]];
        node.setPos(+n, next[0], next[1], next[2]);
        kit.turn(n, Math.atan2(-d[0], -d[2]), Math.atan2(d[1], Math.sqrt(d[0] * d[0] + d[2] * d[2])));
        return true;
    }

    // A kinematic or bodiless node. Used, it takes the player along opts.stops (points),
    // then lets go at opts.exit. opts.fall 0..1: how much of a roller coaster it is.
    // Answers "waiting", "riding" and, for good, "done".
    kit.ride = function (n, opts) {
        var o = kit.options(opts, { stops: [], speed: 6, fall: 0, seat: [0, 0, 0], exit: null, text: "Get in",
                                    needs: null, locked: null });
        var ride = rides[+n] || (rides[+n] = { state: "waiting", leg: 0, t: 0, top: -1e9 });
        if (ride.state === "waiting") {
            if (kit.usable(n, { text: o.text, needs: o.needs, locked: o.locked }) !== "used") return ride.state;
            kit.forget(n);
            kit.hold(n, { seat: o.seat, exit: o.exit });
            ride.state = "riding";
        }
        if (ride.state === "riding" && !advance(n, ride, o)) {
            kit.letGo();
            ride.state = "done";
        }
        return ride.state;
    };
})();
)JS"
