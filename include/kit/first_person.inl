/* kit.firstPerson: walking with the eyes of the player. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var heads = {};
    var DUCK_SECONDS = 0.15, HEAD_ROOM = 0.15;

    function heading(n) {
        var f = kit.facing(n);
        return Math.atan2(-f[0], -f[2]);
    }
    // Something above it that a standing head would be in.
    function low(n, eyes) {
        return physics.raycast(node.getPos(+n), [0, 1, 0], eyes + HEAD_ROOM, { ignore: +n }) !== null;
    }

    // Mouse or right stick looks, the rest is kit.walk; C ducks, and so does a low ceiling.
    // opts.camera is the node that sees; eyes and duck are its height above the origin of
    // the body, which should not be higher than a ducked player. Give kit.use the same
    // camera: { from: camera }. steps: "step" plays `step_<material>` of the floor per stride.
    // Answers {yaw, pitch, height}.
    kit.firstPerson = function (n, opts) {
        var o = kit.options(opts, { camera: null, speed: 3.2, run: 1.7, sneak: 0.45, jump: 0, eyes: 1.1, duck: 0.4,
                                    sensitivity: 0.0025, maxPitch: 1.4, steps: "", dive: null });
        var me = heads[+n] || (heads[+n] = { yaw: heading(n), pitch: 0, height: o.eyes });
        o.sensitivity *= kit.setting("mouse", 1);
        // a sequence turns the player with its picture (kit.cutscene.update)
        var look = kit.shared("scene-look-" + +n, null);
        if (look) {
            me.yaw = look[0];
            me.pitch = look[1];
            kit.share("scene-look-" + +n, null);
        }
        me.yaw += physics.groundTurn(n) - input.mouseDX() * o.sensitivity;
        me.pitch = kit.clamp(me.pitch - input.mouseDY() * o.sensitivity, -o.maxPitch, o.maxPitch);
        var held = kit.carried(n);
        // in water C dives instead
        o.low = !held && !kit.afloat(n, o.eyes) && (input.key("c") || low(n, o.eyes));
        o.facing = me.yaw;
        o.pitch = me.pitch;
        o.head = me.height;
        if (!held) kit.stride(n, o);
        var want = o.low ? o.duck : o.eyes, step = (o.eyes - o.duck) * state.dt / DUCK_SECONDS;
        me.height += kit.clamp(want - me.height, -step, step);
        kit.turn(n, me.yaw, 0);
        kit.posture(n, me.height, !!held && held.hidden);
        if (o.camera !== null) {
            var p = node.getPos(+n);
            node.setPos(+o.camera, p[0], p[1] + me.height, p[2]);
            kit.turn(o.camera, me.yaw, me.pitch);
        }
        game.player(n, held ? "held" : "look", me.yaw, { pitch: me.pitch, turn: o.sensitivity, eyes: o.camera });
        return me;
    };
})();
)JS"
