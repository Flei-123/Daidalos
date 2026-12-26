/* nav.*: walkable ground and paths (src/nav/). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var list = typeof __game_list === "function" ? __game_list : function () { return null; };
    var call = typeof __game === "function" ? __game : function () { return 0; };
    var ROLES = { auto: 0, obstacle: 1, ignore: 2 };

    function xyz(v) { return v.x === undefined ? v : [v.x, v.y, v.z]; }
    // A point, or where a node is.
    function at(v) { return typeof v === "number" || v.__n !== undefined ? node.getPos(+v) : xyz(v); }

    // options: cellSize, radius, height, step, slope (degrees), min and max
    // ([x, y, z] of the area). Call it in init(); it holds for the whole run.
    function setup(options) {
        var o = options || {}, lo = o.min || [0, 0, 0], hi = o.max || [0, 0, 0];
        call("nav.setup", "", o.cellSize || 0, o.radius || 0, o.height || 0, o.step || 0, o.slope || 0,
             lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
    }

    // { complete, points: [[x, y, z], ...] } after `from`, or null without
    // walkable ground at the start. Not complete: it ends as close as it gets.
    function path(from, to) {
        var a = at(from), b = at(to);
        var r = list("nav.path", "", a[0], a[1], a[2], b[0], b[1], b[2]);
        if (!r) return null;
        var points = [];
        for (var i = 1; i + 2 < r.length; i += 3) points.push([r[i], r[i + 1], r[i + 2]]);
        return { complete: r[0] === 1, points: points };
    }

    function nearest(point) {
        var p = at(point);
        return list("nav.nearest", "", p[0], p[1], p[2]);
    }

    // "obstacle": blocks where it is, however it moves (kinematic bodies do by
    // themselves). "ignore": never blocks. "auto": by its motion type.
    function role(n, name) { call("nav.role", "", +n, ROLES[name || "auto"]); }

    globalThis.nav = { setup: setup, path: path, nearest: nearest, role: role };
})();
)JS"
