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
    // JSON in the store. "run-" and "scene-" keys are how behaviours tell each
    // other things; without a store (no running game) nothing is shared.
    kit.shared = function (key, fallback) {
        var text = typeof store === "undefined" ? null : store.get(key);
        return text === null ? fallback : JSON.parse(text);
    };
    kit.share = function (key, value) {
        if (typeof store !== "undefined") store.set(key, JSON.stringify(value));
    };

    kit.clamp = function (v, lo, hi) { return v < lo ? lo : v > hi ? hi : v; };

    var held = {};
    // True only when the key was up at the previous call: ask once per frame.
    kit.pressed = function (name) {
        var now = !!input.key(name), was = !!held[name];
        held[name] = now;
        return now && !was;
    };

    // Where a node's -Z points: the way it looks.
    kit.facing = function (n) {
        var q = node.getRot(+n), x = q[0], y = q[1], z = q[2], w = q[3];
        return [-2 * (x * z + w * y), -2 * (y * z - w * x), -(1 - 2 * (x * x + y * y))];
    };
    // A point for [x, y, z] or for a node.
    kit.point = function (v) { return typeof v === "number" || v.__n !== undefined ? node.getPos(+v) : v; };

    // Yaw around Y, then pitch around X; yaw 0 looks along -Z like a camera.
    kit.forward = function (yaw, pitch) {
        return [-Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), -Math.cos(yaw) * Math.cos(pitch)];
    };
    kit.turn = function (n, yaw, pitch) {       // pitch 0 when left out
        pitch = pitch || 0;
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
