/* kit.hold, kit.letGo, kit.heldBy, kit.carried, kit.hideout: the player in a hiding
 * place or on a ride. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var HELD = "scene-held";
    var guests = {};

    // Takes hold of the player. opts.seat: where it sits, in metres from the node's origin,
    // turning with it; opts.exit: where it stands afterwards, default where it came from.
    kit.hold = function (n, opts) {
        var o = kit.options(opts, { seat: [0, 0, 0], exit: null, hidden: false });
        kit.share(HELD, { by: +n, seat: o.seat, exit: o.exit, hidden: o.hidden });
    };
    kit.letGo = function () { kit.share(HELD, null); };
    // {by, seat, exit, hidden}, or null for a player who may walk.
    kit.heldBy = function () { return kit.shared(HELD, null); };

    kit.rotated = rotated;      // a direction turned like a node
    function rotated(q, v) {
        var tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]);
        var tz = 2 * (q[0] * v[1] - q[1] * v[0]);
        return [v[0] + q[3] * tx + q[1] * tz - q[2] * ty, v[1] + q[3] * ty + q[2] * tx - q[0] * tz,
                v[2] + q[3] * tz + q[0] * ty - q[1] * tx];
    }

    // For whatever moves the player (kit.walk, kit.firstPerson): sits where it is held.
    // Answers what holds it, null when it is free.
    kit.carried = function (n) {
        var held = kit.heldBy(), guest = guests[+n];
        if (!held) {
            if (guest) node.setPos(+n, guest[0], guest[1], guest[2]);
            delete guests[+n];
            return null;
        }
        if (!guest) guests[+n] = held.exit || node.getPos(+n);
        var p = node.getPos(held.by), seat = rotated(node.getRot(held.by), held.seat);
        node.setPos(+n, p[0] + seat[0], p[1] + seat[1], p[2] + seat[2]);
        body.setVel(+n, 0, 0, 0);
        return held;
    };

    // A cupboard, a curtain: used once the player is inside and creatures do not see it,
    // used again it is out. Who saw it go in still knows for a moment (kit.enemy's
    // `memory`). Make it an empty node with an open front. True while somebody is inside.
    kit.hideout = function (n, opts) {
        var o = kit.options(opts, { text: "Hide", leave: "Get out", seat: [0, 0, 0] });
        var held = kit.heldBy(), inside = !!held && held.by === +n;
        if (kit.usable(n, { text: inside ? o.leave : o.text, hides: true }) !== "used") return inside;
        if (inside) kit.letGo();
        else kit.hold(n, { seat: o.seat, hidden: true });
        return !inside;
    };
})();
)JS"
