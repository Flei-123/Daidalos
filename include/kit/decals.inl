/* kit.decal, kit.wipe and kit.trail: pictures laid on surfaces (docs/DECALS.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var call = typeof __game === "function" ? __game : function () { return 0; };
    var DEEP = 0.12;            // metres a decal reaches into the surface and out of it, unless told

    // Lays the material (a .daimat) on a surface. opts.at and opts.normal are what
    // physics.raycast answers as point and normal; opts.on: the node it sticks to, its `node`.
    // opts.size: metres, or [width, height, depth]; opts.turn: radians; opts.life: seconds until
    // it fades for opts.fade seconds, 0 = stays. Returns its number, for kit.wipe.
    kit.decal = function (material, opts) {
        var o = kit.options(opts, { at: [0, 0, 0], normal: [0, 1, 0], on: 0, size: 0.5, turn: 0, color: [1, 1, 1], opacity: 1, life: 0, fade: 2 });
        var s = typeof o.size === "number" ? [o.size, o.size] : o.size, c = o.color, p = o.at, n = o.normal;
        return call("decal", material, p[0], p[1], p[2], n[0], n[1], n[2], s[0], s[1], s[2] || DEEP * 2,
                    c[0], c[1], c[2], o.turn, o.opacity, o.life, o.fade, +o.on);
    };
    // Fades one out, at once without `seconds`. False when it is gone already.
    kit.wipe = function (number, seconds) { return call("decal.wipe", "", number, seconds || 0) === 1; };

    var walks = {};
    var FLOOR_BELOW = 2.5;      // metres below the origin of a body that still count as its floor

    // Call it every tick: leaves the prints of n's feet, left and right in turn. A picture is a
    // right foot, toes up. opts.length: how many prints until the soles are dry, 0 = never;
    // give the call only where the feet get wet, and it starts anew.
    kit.trail = function (n, material, opts) {
        var o = kit.options(opts, { step: 0.7, apart: 0.12, size: [0.13, 0.32], opacity: 1, life: 20, fade: 10, length: 0, wet: true });
        var p = node.getPos(+n), w = walks[+n] || (walks[+n] = { at: p, side: 1, left: 0 });
        if (o.wet) w.left = o.length || 1;
        var dx = p[0] - w.at[0], dz = p[2] - w.at[2], gone = Math.sqrt(dx * dx + dz * dz);
        if (!(gone >= o.step)) return;
        w.at = p;
        w.side = -w.side;
        if (w.left <= 0) return;
        var floor = physics.raycast(p, [0, -1, 0], FLOOR_BELOW, { ignore: +n });
        if (!floor) return;
        var fx = dx / gone, fz = dz / gone, out = w.side * o.apart;
        kit.decal(material, {
            at: [floor.point[0] - fz * out, floor.point[1], floor.point[2] + fx * out], normal: floor.normal, on: floor.node,
            size: [w.side * o.size[0], o.size[1]], turn: Math.atan2(-fx, -fz), life: o.life, fade: o.fade,
            opacity: o.opacity * (o.length ? w.left / o.length : 1)
        });
        if (!o.wet) w.left -= 1;
    };
})();
)JS"
