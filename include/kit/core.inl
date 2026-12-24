/* The shared helpers of kit.*; loads before the other kit parts. */
R"JS(
// ---- kit: ready made parts for behaviours ---------------------------------
(function () {
    var kit = globalThis.kit = {};
    kit.options = function (given, defaults) {
        var out = {};
        for (var key in defaults) out[key] = given && given[key] !== undefined ? given[key] : defaults[key];
        return out;
    };
    kit.clamp = function (v, lo, hi) { return v < lo ? lo : v > hi ? hi : v; };

    var held = {};
    // True only when the key was up at the previous call: ask once per frame.
    kit.pressed = function (name) {
        var now = !!input.key(name), was = !!held[name];
        held[name] = now;
        return now && !was;
    };

    // Yaw around Y, then pitch around X; yaw 0 looks along -Z like a camera.
    kit.forward = function (yaw, pitch) {
        return [-Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), -Math.cos(yaw) * Math.cos(pitch)];
    };
    kit.turn = function (n, yaw, pitch) {
        var cy = Math.cos(yaw / 2), sy = Math.sin(yaw / 2);
        var cp = Math.cos(pitch / 2), sp = Math.sin(pitch / 2);
        node.setRot(+n, cy * sp, sy * cp, -sy * sp, cy * cp);
    };
    kit.distance = function (a, b) {
        var p = node.getPos(+a), q = node.getPos(+b);
        return Math.sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) +
                         (p[2] - q[2]) * (p[2] - q[2]));
    };
})();
)JS"
