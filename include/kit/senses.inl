/* kit.sees, kit.noise, kit.hears: what a creature perceives. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var NOISES = "scene-noise";
    var KEPT_TICKS = 2;         // every listener runs once within that, whatever the script order

    function toward(a, b) { return [b[0] - a[0], b[1] - a[1], b[2] - a[2]]; }
    function length(v) { return Math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

    function clear(from, to, ignore) {
        var d = toward(from, to);
        return !physics.raycast(from, d, length(d), { ignore: ignore });
    }

    // range m, fov degrees, eyes and top: height above the node's origin of the
    // viewer's eyes and of the target's head. Closer than `near` needs no angle.
    kit.sees = function (n, target, opts) {
        var o = kit.options(opts, { range: 12, fov: 110, eyes: 0.5, top: 0.5, near: 1.2 });
        var eye = node.getPos(+n), middle = node.getPos(+target);
        eye[1] += o.eyes;
        var d = toward(eye, middle), distance = length(d);
        if (distance > o.range) return false;
        var f = kit.facing(n), flat = Math.sqrt((d[0] * d[0] + d[2] * d[2]) * (f[0] * f[0] + f[2] * f[2])) || 1;
        if (distance > o.near && (d[0] * f[0] + d[2] * f[2]) / flat < Math.cos(o.fov * Math.PI / 360)) return false;
        // The head too: peeking over a crate counts.
        return clear(eye, middle, [n, target]) || clear(eye, [middle[0], middle[1] + o.top, middle[2]], [n, target]);
    };

    // A sound creatures can hear within `radius` metres: 1.5 sneaking, 6 walking,
    // 14 running, more for a slammed door. `at` is a node or [x, y, z].
    kit.noise = function (at, radius, kind) {
        var tick = game.tick(), board = kit.shared(NOISES, { seq: 0, list: [] });
        board.list = board.list.filter(function (e) { return tick - e.tick <= KEPT_TICKS; });
        board.list.push({ seq: ++board.seq, tick: tick, at: kit.point(at), radius: radius,
                          kind: kind || "noise", by: at.__n !== undefined ? at.__n : typeof at === "number" ? at : 0 });
        kit.share(NOISES, board);
    };

    // The loudest new noise `n` can hear, or null. `ear` remembers what it has
    // heard already: pass the same object every time. Walls muffle.
    kit.hears = function (n, ear, opts) {
        var o = kit.options(opts, { hearing: 1, muffle: 0.5, eyes: 0.5 });
        var here = node.getPos(+n), best = null, strength = 0;
        here[1] += o.eyes;
        kit.shared(NOISES, { list: [] }).list.forEach(function (e) {
            if (e.seq <= (ear.seq || 0) || e.by === +n) return;
            ear.seq = e.seq;
            var distance = length(toward(here, e.at)), reach = e.radius * o.hearing;
            if (distance <= reach && distance > reach * o.muffle && !clear(here, e.at, [n, e.by])) return;
            if (reach - distance >= strength && distance <= reach) { best = e; strength = reach - distance; }
        });
        return best;
    };
})();
)JS"
