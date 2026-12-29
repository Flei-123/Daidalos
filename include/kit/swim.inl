/* kit.swim and kit.breath: swimming, diving and holding the breath (docs/DIVING.md).
 * kit.stride calls kit.swim, so whoever walks can swim. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var GRAVITY = 9.81;
    var EYES = 1.1;             // height of the eyes above the body if nobody says
    var CHEST = 0.35;           // below the eyes; water above it carries the body
    var FLOATING = 0.2;         // eyes above the surface; less than CHEST, or it flickers
    var SURFACE_PULL = 4;       // 1/s towards the floating height

    function above(p, height) { return [p[0], p[1] + height, p[2]]; }

    function fresh(o) { return { air: o.air, full: o.air, under: false, low: false, out: false }; }

    // The air a body has left: { air, full, under, low, out }, seconds. null before its
    // first step.
    kit.breath = function (n) { return kit.shared("scene-breath-" + +n, null); };

    function breathe(n, o, under) {
        var b = kit.breath(n) || fresh(o), said = [];
        b.full = o.air;
        if (under !== b.under) said.push(under ? "under" : "surfaced");
        b.under = under;
        b.air = kit.clamp(b.air + (under ? -state.dt : state.dt * o.recover), 0, o.air);
        if (under && !b.low && b.air <= o.lowAir) said.push("low");
        if (under && !b.out && b.air <= 0) said.push("out");
        b.low = b.air <= o.lowAir;
        b.out = b.air <= 0;
        kit.share("scene-breath-" + +n, b);
        if (o.breath) said.forEach(function (what) { o.breath(what, b); });
    }

    // Whether the water carries this body, its eyes `eyes` above its origin.
    kit.afloat = function (n, eyes) {
        var deep = water.depth(above(node.getPos(+n), (eyes || EYES) - CHEST));
        return deep !== null && deep > 0;
    };

    // `steep`: how much of swimming ahead goes up, -1..1
    function climb(n, o, eyes, steep) {
        if (input.key("space")) return o.speed;
        if (input.key("c")) return -o.speed;
        var vy = o.rise + steep * o.speed;
        var deep = water.depth(above(node.getPos(+n), eyes));
        // floats with the head out instead of leaping from the water
        return deep === null ? vy : Math.min(vy, (deep + FLOATING) * SURFACE_PULL);
    }

    // Called by kit.stride with the options of the walker and its steering x, z. Looks
    // after the air and, in water deep enough, moves the body: then answers the way it
    // goes, [x, z], otherwise null. walker.dive: speed m/s, air seconds, lowAir, recover
    // (seconds of air per second), rise m/s, breath(what, state) which hears "under",
    // "surfaced", "low" and "out"; what drowning does is the game's business.
    kit.swim = function (n, walker, x, z) {
        var o = kit.options(walker.dive, { speed: 1.8, air: 30, lowAir: 10, recover: 8, rise: 0.15,
                                           breath: null });
        var eyes = walker.eyes || EYES, pitch = walker.pitch || 0, facing = walker.facing || 0;
        var deep = water.depth(above(node.getPos(+n), walker.head || eyes));
        breathe(n, o, deep !== null && deep > 0);
        if (!kit.afloat(n, eyes)) return null;
        var c = Math.cos(facing), s = Math.sin(facing), flat = Math.cos(pitch);
        var dx = x * c + z * flat * s, dz = z * flat * c - x * s;
        // the step that follows adds gravity, which the water takes back
        var vy = climb(n, o, eyes, -z * Math.sin(pitch)) + GRAVITY * state.dt;
        body.setVel(+n, dx * o.speed, vy, dz * o.speed);
        return [dx, dz];
    };
})();
)JS"
