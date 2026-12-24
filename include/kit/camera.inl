/* kit.lookAt and kit.follow: third person camera. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    kit.lookAt = function (n, point) {
        var p = node.getPos(+n);
        var x = point[0] - p[0], y = point[1] - p[1], z = point[2] - p[2];
        kit.turn(n, Math.atan2(-x, -z), Math.atan2(y, Math.sqrt(x * x + z * z)));
    };

    // opts.behind keeps the camera at the target's back; otherwise opts.yaw.
    kit.follow = function (camera, target, opts) {
        var o = kit.options(opts, { distance: 8, height: 3.5, yaw: 0, behind: false,
                                    smooth: 0.15, aim: 0.8 });
        var t = node.getPos(+target), yaw = o.yaw;
        if (o.behind) {
            var q = node.getRot(+target);
            yaw = Math.atan2(2 * (q[1] * q[3] + q[0] * q[2]), 1 - 2 * (q[0] * q[0] + q[1] * q[1]));
        }
        var want = [t[0] + Math.sin(yaw) * o.distance, t[1] + o.height, t[2] + Math.cos(yaw) * o.distance];
        var p = node.getPos(+camera), k = o.smooth > 0 ? Math.min(1, state.dt / o.smooth) : 1;
        node.setPos(+camera, p[0] + (want[0] - p[0]) * k, p[1] + (want[1] - p[1]) * k,
                    p[2] + (want[2] - p[2]) * k);
        kit.lookAt(camera, [t[0], t[1] + o.aim, t[2]]);
    };
})();
)JS"
