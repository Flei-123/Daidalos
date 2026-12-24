/* kit.chase and kit.patrol: simple enemies. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    // Steers along the ground towards a point; true once it is within reach.
    function steer(n, to, speed, reach) {
        var p = node.getPos(+n), v = body.getVel(+n);
        var x = to[0] - p[0], z = to[2] - p[2], length = Math.sqrt(x * x + z * z);
        if (length <= reach) { body.setVel(+n, 0, v[1], 0); return true; }
        body.setVel(+n, x / length * speed, v[1], z / length * speed);
        kit.turn(n, Math.atan2(-x, -z), 0);
        return false;
    }

    // "idle" (out of sight), "chase" or "reach".
    kit.chase = function (n, target, opts) {
        var o = kit.options(opts, { speed: 2.5, sight: 12, reach: 1.2 });
        if (kit.distance(n, target) > o.sight) {
            var v = body.getVel(+n);
            body.setVel(+n, 0, v[1], 0);
            return "idle";
        }
        return steer(n, node.getPos(+target), o.speed, o.reach) ? "reach" : "chase";
    };

    var routes = {};
    // Walks the points [[x, y, z], ...] round and round.
    kit.patrol = function (n, points, opts) {
        var o = kit.options(opts, { speed: 2, reach: 0.3 });
        var at = routes[+n] || 0;
        if (steer(n, points[at], o.speed, o.reach)) routes[+n] = (at + 1) % points.length;
    };
})();
)JS"
