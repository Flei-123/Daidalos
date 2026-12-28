/* kit.valve: a wheel that turns while the use key is held on it. Part of
 * DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var valves = {};

    function turn(n, valve, o, progress) {
        var half = progress * o.turns * Math.PI, s = Math.sin(half), c = Math.cos(half);
        var a = o.axis, q = valve.rest;
        var x = a[0] * s, y = a[1] * s, z = a[2] * s;
        node.setRot(+n, c * q[0] + x * q[3] + y * q[2] - z * q[1],
                    c * q[1] - x * q[2] + y * q[3] + z * q[0],
                    c * q[2] + x * q[1] - y * q[0] + z * q[3],
                    c * q[3] - x * q[0] - y * q[1] - z * q[2]);
    }

    // Call every frame on the wheel. seconds of holding to open it, turns it makes on the
    // way, axis it turns about (world). Keeps what was turned. opts.flag: set when open.
    // Answers 0 to 1.
    kit.valve = function (n, opts) {
        var o = kit.options(opts, { seconds: 3, turns: 2, axis: [0, 0, 1], text: "Turn the valve",
                                    needs: null, locked: null, flag: null });
        var valve = valves[+n] || (valves[+n] = { done: kit.keep(n) || 0, held: 0, rest: node.getRot(+n) });
        var left = o.seconds - valve.done;
        if (left <= 0) {
            kit.forget(n);
            turn(n, valve, o, 1);
            return 1;
        }
        var outcome = kit.usable(n, { text: o.text, hold: left, needs: o.needs, locked: o.locked });
        var held = outcome === "used" ? left : kit.holding(n);
        if (held === 0 && valve.held > 0) valve.done = kit.keep(n, valve.done + valve.held);
        valve.held = held;
        if (outcome === "used") {
            valve.done = kit.keep(n, o.seconds);
            valve.held = 0;
            if (o.flag) kit.flag(o.flag, true);
        }
        var progress = Math.min(1, (valve.done + valve.held) / o.seconds);
        turn(n, valve, o, progress);
        return progress;
    };
})();
)JS"
