/* kit.figure: feet on the ground, hands on ladder and ledge, head on its target for a
 * skinned node (docs/FIGURES.md). Call once per frame. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;

    function point(v) {
        if (v === null || v === undefined) return null;
        if (typeof v === "number" || v.__n !== undefined) return node.getPos(+v);
        return v.x === undefined ? v : [v.x, v.y, v.z];
    }

    function parts(o) {
        var out = [];
        o.legs.forEach(function (l) { out.push("leg " + l.bones.join(" ")); });
        o.hands.forEach(function (h) { out.push("hand " + h.bones.join(" ")); });
        if (o.head) out.push("head " + o.head);
        if (o.upper) out.push("upper " + o.upper.from + " " + o.upper.clip);
        if (o.clip) out.push("clip " + o.clip);
        return out.join(";");
    }

    // How the limbs behave on a way: on its rungs, pulled up off the ground, or walking.
    var LIMBS = { climb: 1, jump: 2, mantle: 2 };

    // World targets of the hands (on a ladder: in the body's frame): what was asked for,
    // or the edge being climbed, each hand on its own side of it.
    function handTargets(n, o, way) {
        if (way && way.posture === "climb") return o.hands.map(function (h) { return h.at; });
        if (!way || way.posture !== "mantle") return o.reach.map(point);
        var turn = node.getRot(n);
        return o.hands.map(function (h) {
            var side = kit.rotated(turn, [h.at[0], 0, 0]);
            return [way.to[0] + side[0], way.to[1] + side[1], way.to[2] + side[2]];
        });
    }

    // options: legs [{bones: [hip, knee, foot], at: [x, z], group}], hands [{bones, at: [x, y, z]}],
    // head, clip, upper {from, clip}, stride, lift, swing, sole, origin, look, reach [points]
    kit.figure = function (n, options) {
        var o = kit.options(options, { legs: [], hands: [], head: "", clip: "", upper: null, stride: 0.5,
                                       lift: 0.12, swing: 0.22, sole: 0.08, origin: 0, look: null,
                                       reach: [] });
        var way = kit.way(+n);
        var look = point(o.look), hands = handTargets(+n, o, way);
        var args = ["figure.update", parts(o), +n, o.stride, o.lift, o.swing, o.sole, o.origin, state.dt,
                    (way && LIMBS[way.posture]) || 0, look ? 1 : 0].concat(look || [0, 0, 0]);
        args.push(o.legs.length);
        o.legs.forEach(function (l, i) {
            args.push(l.at[0], o.origin, l.at[1], l.group === undefined ? i % 2 : l.group);
        });
        args.push(hands.length);
        hands.forEach(function (h) { args.push(h[0], h[1], h[2]); });
        __game.apply(null, args);
    };

    // [{point, down, above}] per leg: where it touches and how far above the ground that is.
    kit.figureFeet = function (n) {
        var r = __game_list("figure.feet", "", +n) || [], out = [];
        for (var i = 0; i + 4 < r.length; i += 5)
            out.push({ point: [r[i], r[i + 1], r[i + 2]], down: r[i + 3] === 1, above: r[i + 4] });
        return out;
    };
    kit.figureJoint = function (n, name) { return __game_list("figure.joint", name, +n); };
})();
)JS"
