/* kit.stride, kit.walk and kit.fly: keyboard driven movement. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    function axis(plus, plusArrow, minus, minusArrow) {
        return (input.key(plus) || input.key(plusArrow) ? 1 : 0) -
               (input.key(minus) || input.key(minusArrow) ? 1 : 0);
    }

    // Keys, or a gamepad stick where the keys rest. The pad's x is right, y down.
    function steerX() { return axis("d", "right", "a", "left") || (input.pad ? input.pad().lx : 0); }
    function steerZ() { return axis("s", "down", "w", "up") || (input.pad ? input.pad().ly : 0); }

    var strides = {};
    var SLOW_TILT = 0.5;        // a stick pushed less than this sneaks
    var STRIDE_SECONDS = 0.35;
    var STEP_REACH = 2.5;       // m below the origin of a body that still counts as its floor
    var LOUDEST_STEP = 14;      // noise radius of a running step, played at full volume
    // Shift runs, C sneaks; how loud the steps are follows.
    function gait(o, tilt) {
        if (input.key("c") || o.low) return { speed: o.speed * o.sneak, noise: 1.5 };
        if (input.key("shift")) return { speed: o.speed * o.run, noise: 14 };
        if (tilt < SLOW_TILT) return { speed: o.speed, noise: 1.5 };    // the tilt slows it already
        return { speed: o.speed, noise: 6 };
    }
    // `steps` names a switch event of the bank, cased by the floor's material; a bank without it stays silent.
    function stepSound(n, steps, radius) {
        var floor = physics.raycast(node.getPos(+n), [0, -1, 0], STEP_REACH, { ignore: +n });
        if (floor) audio.play(steps, { switch: { surface: physics.matter(floor.node) },
                                       volume: Math.sqrt(radius / LOUDEST_STEP) });
    }

    function footsteps(n, moving, radius, steps) {
        var left = (strides[+n] || 0) - state.dt;
        if (!moving || !body.grounded(+n)) { strides[+n] = 0; return; }
        if (left <= 0) {
            kit.noise(n, radius, "step");
            if (steps) stepSound(n, steps, radius);
            left = STRIDE_SECONDS;
        }
        strides[+n] = left;
    }

    // The legs of kit.walk and kit.firstPerson: moves the body, W along o.facing, and is
    // heard. o.low: goes slowly whatever the keys say. Answers the way it goes, [x, z].
    kit.stride = function (n, o) {
        var x = steerX(), z = steerZ(), tilt = Math.sqrt(x * x + z * z);
        // Never faster diagonally, but a gently tilted stick stays gentle.
        x /= Math.max(1, tilt); z /= Math.max(1, tilt);
        var swum = kit.swim(n, o, x, z);
        if (swum) { strides[+n] = 0; return swum; }
        var c = Math.cos(o.facing), s = Math.sin(o.facing), v = body.getVel(+n);
        var up = kit.pressed("space") && o.jump && body.grounded(+n) ? o.jump : v[1];
        var dx = x * c + z * s, dz = z * c - x * s;
        var g = gait(o, x || z ? Math.min(1, tilt) : 1);
        body.setVel(+n, dx * g.speed, up, dz * g.speed);
        footsteps(n, x || z, g.noise, o.steps);
        return [dx, dz];
    };

    // W is -Z, the way an unturned camera looks. opts.facing (radians) turns it.
    kit.walk = function (n, opts) {
        var o = kit.options(opts, { speed: 5, jump: 6, facing: 0, run: 1.6, sneak: 0.4, steps: "",
                                    dive: null });
        var held = kit.carried(n);
        game.player(n, held ? "held" : "walk", o.facing);
        if (held) return;
        var way = kit.stride(n, o);
        if (way[0] || way[1]) kit.turn(n, Math.atan2(-way[0], -way[1]), 0);
    };

    // Call in init() of the player: stands where game.changeScene asked for.
    kit.arrive = function (n) {
        var name = game.spawn(), at = name ? +scene.find(name) : 0;
        if (at <= 0) return false;
        var p = node.getPos(at), q = node.getRot(at);
        node.setPos(+n, p[0], p[1], p[2]);
        node.setRot(+n, q[0], q[1], q[2], q[3]);
        return true;
    };

    var flights = {};
    // A/D turn, W climbs, S dives, shift is the boost.
    kit.fly = function (n, opts) {
        var o = kit.options(opts, { speed: 14, boost: 26, turn: 1.6, climb: 1.2, maxPitch: 1.1,
                                    mouse: 0.003, gravity: 9.81, yaw: 0 });
        game.player(n, "fly");
        var f = flights[+n] || (flights[+n] = { yaw: o.yaw, pitch: 0 }), dt = state.dt;
        f.yaw -= steerX() * o.turn * dt + input.mouseDX() * o.mouse;
        f.pitch -= steerZ() * o.climb * dt - input.mouseDY() * o.mouse;
        f.pitch = kit.clamp(f.pitch, -o.maxPitch, o.maxPitch);
        var d = kit.forward(f.yaw, f.pitch), speed = input.key("shift") ? o.boost : o.speed;
        // The next physics tick pulls the body down by gravity * dt; give it back.
        body.setVel(+n, d[0] * speed, d[1] * speed + o.gravity * dt, d[2] * speed);
        kit.turn(n, f.yaw, f.pitch);
        return f;
    };
})();
)JS"
