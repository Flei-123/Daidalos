/* kit.slime: a pump for a slime node (docs/SLIME.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var flows = {};

    function towards(from, to, step) { return from < to ? Math.min(to, from + step) : Math.max(to, from - step); }

    // Call it every tick. opts.on: does the pump run; opts.speed: metres a second;
    // opts.inertia: seconds until the mass has followed the pump; opts.level: 0..1 it
    // fills or empties to, by opts.rise a second while it flows. Returns the speed now.
    kit.slime = function (n, opts) {
        var o = kit.options(opts, { on: true, speed: 0.12, inertia: 1.2, level: null, rise: 0.05 });
        var wanted = o.on ? o.speed : 0, flow = flows[+n] === undefined ? wanted : flows[+n];
        flow += (wanted - flow) * Math.min(1, state.dt / Math.max(o.inertia, state.dt));
        if (Math.abs(flow - wanted) < 1e-4) flow = wanted;
        flows[+n] = flow;
        if (flow !== 0) node.setNum(+n, "slime.travel", node.getNum(+n, "slime.travel") + flow * state.dt);
        if (o.level !== null && o.speed !== 0) {
            var level = node.getNum(+n, "slime.level"), goal = kit.clamp(o.level, 0, 1);
            var step = o.rise * Math.abs(flow / o.speed) * state.dt;
            if (level !== goal && step > 0) node.setNum(+n, "slime.level", towards(level, goal, step));
        }
        return flow;
    };
})();
)JS"
