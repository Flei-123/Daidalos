/* kit.lookAt and kit.follow: third person camera. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    kit.lookAt = function (n, point) {
        var p = node.getPos(+n);
        var x = point[0] - p[0], y = point[1] - p[1], z = point[2] - p[2];
        kit.turn(n, Math.atan2(-x, -z), Math.atan2(y, Math.sqrt(x * x + z * z)));
    };

    var frames = {};            // how each leaning camera is turned, as a rotation
    var NEAREST = 0.8;          // metres a wall may push the camera towards the target

    function back(q) { return Math.atan2(2 * (q[1] * q[3] + q[0] * q[2]), 1 - 2 * (q[0] * q[0] + q[1] * q[1])); }

    function mixed(from, to, k) {
        var near = from[0] * to[0] + from[1] * to[1] + from[2] * to[2] + from[3] * to[3] < 0 ? -1 : 1;
        var q = from.map(function (v, i) { return v + (to[i] * near - v) * k; });
        var size = Math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]) || 1;
        return q.map(function (v) { return v / size; });
    }

    // Moves `eye` to this side of what stands between it and `from`. A crate flying by is no wall.
    function cleared(from, eye, target, gap) {
        var d = [eye[0] - from[0], eye[1] - from[1], eye[2] - from[2]];
        var far = Math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (far < NEAREST) return eye;
        d = d.map(function (v) { return v / far; });
        var wall = physics.raycast(from, d, far + gap, { ignore: +target, fixed: true });
        if (!wall) return eye;
        var stay = Math.max(NEAREST, wall.distance - gap);
        return from.map(function (v, i) { return v + d[i] * stay; });
    }

    // The way the camera is turned about the target: upright, or in `turn` seconds like the target.
    function frameOf(camera, target, o, yaw) {
        var upright = [0, Math.sin(yaw / 2), 0, Math.cos(yaw / 2)];
        if (o.lean === null) { delete frames[+camera]; return upright; }
        var to = o.lean ? node.getRot(+target) : upright;
        frames[+camera] = mixed(frames[+camera] || to, to, o.turn > 0 ? Math.min(1, state.dt / o.turn) : 1);
        return frames[+camera];
    }

    // Looks at `point` with `up` as the upper side of the picture.
    function lookWith(camera, point, up) {
        kit.lookAt(camera, point);
        var side = kit.rotated(node.getRot(+camera), [1, 0, 0]), top = kit.rotated(node.getRot(+camera), [0, 1, 0]);
        var roll = Math.atan2(-(up[0] * side[0] + up[1] * side[1] + up[2] * side[2]),
                              up[0] * top[0] + up[1] * top[1] + up[2] * top[2]) / 2;
        var q = node.getRot(+camera), s = Math.sin(roll), c = Math.cos(roll);
        node.setRot(+camera, q[0] * c + q[1] * s, q[1] * c - q[0] * s, q[2] * c + q[3] * s, q[3] * c - q[2] * s);
    }

    // opts.behind keeps the camera at the target's back; otherwise opts.yaw. opts.lean turns it over
    // with the target (true) or back upright (false). opts.clear: metres it keeps from walls.
    kit.follow = function (camera, target, opts) {
        var o = kit.options(opts, { distance: 8, height: 3.5, yaw: 0, behind: false, smooth: 0.15, aim: 0.8,
                                    lean: null, turn: 0.15, clear: 0 });
        var t = node.getPos(+target), yaw = o.behind ? back(node.getRot(+target)) : o.yaw;
        var frame = frameOf(camera, target, o, yaw), up = kit.rotated(frame, [0, 1, 0]);
        var away = kit.rotated(frame, [0, o.height, o.distance]), k = o.smooth > 0 ? Math.min(1, state.dt / o.smooth) : 1;
        var eye = node.getPos(+camera).map(function (v, i) { return v + (t[i] + away[i] - v) * k; });
        var aim = t.map(function (v, i) { return v + up[i] * o.aim; });
        if (o.clear > 0) eye = cleared(aim, eye, target, o.clear);
        node.setPos(+camera, eye[0], eye[1], eye[2]);
        if (o.lean === null) kit.lookAt(camera, aim);
        else lookWith(camera, aim, up);
    };
})();
)JS"
