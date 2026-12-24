/* kit.walk and kit.fly: keyboard driven movement. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    function axis(plus, plusArrow, minus, minusArrow) {
        return (input.key(plus) || input.key(plusArrow) ? 1 : 0) -
               (input.key(minus) || input.key(minusArrow) ? 1 : 0);
    }

    // W is -Z, the way an unturned camera looks. opts.facing (radians) turns it.
    kit.walk = function (n, opts) {
        var o = kit.options(opts, { speed: 5, jump: 6, facing: 0 });
        game.player(n, "walk");
        var x = axis("d", "right", "a", "left"), z = axis("s", "down", "w", "up");
        var length = Math.sqrt(x * x + z * z) || 1;
        x /= length; z /= length;
        var c = Math.cos(o.facing), s = Math.sin(o.facing), v = body.getVel(+n);
        var up = kit.pressed("space") && o.jump && body.grounded(+n) ? o.jump : v[1];
        var dx = x * c + z * s, dz = z * c - x * s;
        body.setVel(+n, dx * o.speed, up, dz * o.speed);
        if (x || z) kit.turn(n, Math.atan2(-dx, -dz), 0);
    };

    var flights = {};
    // A/D turn, W climbs, S dives, shift is the boost.
    kit.fly = function (n, opts) {
        var o = kit.options(opts, { speed: 14, boost: 26, turn: 1.6, climb: 1.2, maxPitch: 1.1,
                                    mouse: 0.003, gravity: 9.81, yaw: 0 });
        game.player(n, "fly");
        var f = flights[+n] || (flights[+n] = { yaw: o.yaw, pitch: 0 }), dt = state.dt;
        f.yaw -= axis("d", "right", "a", "left") * o.turn * dt + input.mouseDX() * o.mouse;
        f.pitch += axis("w", "up", "s", "down") * o.climb * dt - input.mouseDY() * o.mouse;
        f.pitch = kit.clamp(f.pitch, -o.maxPitch, o.maxPitch);
        var d = kit.forward(f.yaw, f.pitch), speed = input.key("shift") ? o.boost : o.speed;
        // The next physics tick pulls the body down by gravity * dt; give it back.
        body.setVel(+n, d[0] * speed, d[1] * speed + o.gravity * dt, d[2] * speed);
        kit.turn(n, f.yaw, f.pitch);
        return f;
    };
})();
)JS"
