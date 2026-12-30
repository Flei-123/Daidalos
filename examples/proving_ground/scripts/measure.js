// Forces, braking distance, sprint and jumps, read off the car while it is driven.
var measure = (function () {
    var G = 9.81, SMOOTH = 0.12, NOTE_SECONDS = 6, STOPPED = 0.4, WORTH = 6, SPRINT = 100 / 3.6, FLIGHT = 0.3;
    var CRASH = 4;              // m/s lost in one tick: that was not the brake
    var GRIP = { asphalt: 1, wet: 0.65, gravel: 0.65, grass: 0.5, sand: 0.5, snow: 0.25, ice: 0.12 };
    var last = null, g = [0, 0], braking = null, sprint = null, flight = null, note = null;

    function turned(q, v) {
        var x = q[0], y = q[1], z = q[2], w = q[3];
        var tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
        return [v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz, v[2] + w * tz + x * ty - y * tx];
    }
    function now() { return Date.now() / 1000; }
    function up(n) { return turned(node.getRot(+n), [0, 1, 0]); }
    function toWorld(n, v) {
        var p = kit.point(n), o = turned(node.getRot(+n), v);
        return [p[0] + o[0], p[1] + o[1], p[2] + o[2]];
    }
    function apart(a, b) { return Math.sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])); }

    function say(text, args) { note = { text: [text, args], until: now() + NOTE_SECONDS }; }

    // What most wheels stand on.
    function surfaceOf(wheels) {
        var count = {}, best = "air";
        wheels.forEach(function (w) {
            if (!w.contact) return;
            var name = (w.ground && w.ground.rigidbody.surface) || "asphalt";
            count[name] = (count[name] || 0) + 1;
            if (best === "air" || count[name] > count[best]) best = name;
        });
        return best;
    }

    // Sideways and lengthways, as the driver is pushed.
    function forces(n) {
        var v = n.velocity, q = node.getRot(+n), right = turned(q, [1, 0, 0]), ahead = turned(q, [0, 0, -1]);
        if (last) {
            var a = [0, 1, 2].map(function (i) { return (v[i] - last[i]) / state.dt / G; });
            var along = function (axis) { return kit.clamp(a[0] * axis[0] + a[1] * axis[1] + a[2] * axis[2], -3, 3); };
            var k = Math.min(1, state.dt / SMOOTH);
            g = [g[0] + (-along(right) - g[0]) * k, g[1] + (-along(ahead) - g[1]) * k];
        }
        last = v;
    }

    function brakes(at, d) {
        var pressed = d.brake > 0 && d.speed > STOPPED || d.handbrake > 0;
        if (!braking && pressed && d.speed > WORTH) braking = { from: at, speed: d.speed, now: d.speed };
        if (!braking) return;
        if (Math.abs(braking.now - d.speed) > CRASH) { braking = null; return; }
        braking.now = d.speed;
        if (Math.abs(d.speed) <= STOPPED) {
            say("@note.brake", { metres: apart(at, braking.from).toFixed(1), speed: Math.round(braking.speed * 3.6), g:
                (braking.speed * braking.speed / 2 / G / Math.max(0.1, apart(at, braking.from))).toFixed(2) });
            braking = null;
        } else if (!pressed && d.brake === 0) braking = null;
    }

    function sprints(d) {
        if (Math.abs(d.speed) < 0.3) sprint = now();
        if (sprint !== null && d.speed >= SPRINT) { say("@note.sprint", { seconds: (now() - sprint).toFixed(1) }); sprint = null; }
        if (d.brake > 0) sprint = null;
    }

    function jumps(at, inAir) {
        if (inAir && !flight) flight = { from: at, since: now(), top: at[1] };
        if (!flight) return;
        flight.top = Math.max(flight.top, at[1]);
        if (inAir) return;
        var seconds = now() - flight.since;
        if (seconds > FLIGHT) say("@note.jump", { metres: apart(at, flight.from).toFixed(1), seconds: seconds.toFixed(1),
                                                  height: (flight.top - flight.from[1]).toFixed(1) });
        flight = null;
    }

    function tick(n, d) {
        var at = kit.point(n), surface = surfaceOf(d.wheels);
        forces(n);
        brakes(at, d);
        sprints(d);
        jumps(at, surface === "air");
        if (note && now() > note.until) note = null;
        return { g: g, surface: surface, grip: GRIP[surface] || 0, note: note && note.text,
                 sliding: d.wheels.some(function (w) { return w.contact && w.sliding; }),
                 wheels: d.wheels.map(function (w) {
                     return { contact: w.contact, load: w.load, slide: w.sliding ? Math.sqrt(w.slip * w.slip + w.sideSlip * w.sideSlip) : 0 };
                 }) };
    }

    return { tick: tick, say: say, up: up, toWorld: toWorld, forget: function () { last = braking = sprint = flight = null; g = [0, 0]; } };
})();
