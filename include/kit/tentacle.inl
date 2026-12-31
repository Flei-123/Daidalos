/* kit.tentacle: a long joint chain that idles, reaches, wraps, follows a curve and draws back
 * without going through the scene; kit.spline: a chain laid on a curve (docs/FIGURES.md).
 * Call once per frame. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var WANT = { idle: 0, reach: 1, wrap: 2, retract: 3, path: 4 };

    function isNode(v) { return typeof v === "number" || v.__n !== undefined; }

    function point(v) {
        if (v === null || v === undefined) return [0, 0, 0];
        if (isNode(v)) return node.getPos(+v);
        return v.x === undefined ? v : [v.x, v.y, v.z];
    }

    // A node, a point, or {at, radius, pitch}.
    function post(wrap) {
        var o = { at: null, radius: 0, pitch: 0, node: 0 };
        if (!wrap) return o;
        if (wrap.at !== undefined) o = { at: wrap.at, radius: wrap.radius || 0, pitch: wrap.pitch || 0, node: 0 };
        else o.at = wrap;
        if (isNode(o.at)) o.node = +o.at;
        return o;
    }

    function want(o) {
        if (o.retract) return WANT.retract;
        if (o.wrap) return WANT.wrap;
        if (o.path && o.path.length) return WANT.path;
        return o.target ? WANT.reach : WANT.idle;
    }

    // options: chain (joint name prefix), target, wrap, path [points or nodes], retract, sway, speed (m/s),
    // radius [root, tip] (m), bend (degrees per joint), through [nodes it may pass] or "all"
    kit.tentacle = function (n, options) {
        var o = kit.options(options, { chain: "arm", target: null, wrap: null, path: null, retract: false, sway: 1,
                                       speed: 2.5, radius: null, bend: 0, through: [], exact: false });
        var around = post(o.wrap), radius = o.radius || [0, 0], path = o.path || [];
        var args = ["tentacle.update", o.chain, +n, state.dt, want(o)].concat(point(o.target), point(around.at));
        args.push(around.radius, around.pitch, around.node, o.sway, o.speed, radius[0], radius[1],
                  o.bend * Math.PI / 180, o.exact ? 1 : 0, path.length);
        path.forEach(function (p) { args.push.apply(args, point(p)); });
        args.push(o.through === "all" ? -1 : o.through.length);
        if (o.through !== "all") o.through.forEach(function (other) { args.push(+other); });
        return __game.apply(null, args) === 1;
    };

    // Spline rig: any chain of joints (tail, neck, cable) lies on the curve through `points`
    // (nodes or [x, y, z]), at once and through everything. options: chain
    kit.spline = function (n, points, options) {
        return kit.tentacle(n, Object.assign({}, options, { path: points, exact: true, through: "all" }));
    };

    // Where the joints are, root to tip, as [x, y, z]; the last one is the tip.
    kit.tentacleJoints = function (n) {
        var r = __game_list("tentacle.joints", "", +n) || [], out = [];
        for (var i = 0; i + 2 < r.length; i += 3) out.push([r[i], r[i + 1], r[i + 2]]);
        return out;
    };
})();
)JS"
