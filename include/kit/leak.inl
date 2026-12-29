/* kit.leak: the jet and the crack of a hole water runs through (docs/DIVING.md).
 * Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var DISCHARGE = 0.6;        // as in src/game/flood/flood_model.cpp
    var SLOWEST = 0.05;         // m^3/s; less only drips

    // Call every tick on the node of an opening. The jet is an emitter (`kind=jet`)
    // that leaves along its +y, by default the opening node itself: turn it the way
    // the water shoots. opts.rate: particles per second per m^3/s; opts.pane: glass that shows
    // opts.cracks while the hole is open. Answers water.opening(n).
    kit.leak = function (n, opts) {
        var o = kit.options(opts, { jet: +n, rate: 900, most: 1200, pane: 0, cracks: 0.55 });
        var now = water.opening(n);
        if (!now) return null;
        var open = node.getNum(+n, "opening.open"), size = node.getVec(+n, "opening.size");
        var area = size[0] * size[1] * open, flow = Math.abs(now.flow);
        var running = flow > SLOWEST && area > 0;
        node.setNum(+o.jet, "emitter.enabled", running ? 1 : 0);
        if (running) {
            node.setNum(+o.jet, "emitter.speed", flow / (area * DISCHARGE));
            node.setNum(+o.jet, "emitter.rate", Math.min(o.most, flow * o.rate));
        }
        if (o.pane) node.setNum(+o.pane, "glass.cracks", open > 0 ? o.cracks : 0);
        return now;
    };
})();
)JS"
