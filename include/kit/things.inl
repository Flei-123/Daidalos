/* kit.door, kit.lever, kit.pickup: ready made usable things. Part of
 * DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var doors = {}, levers = {};
    var DOOR_NOISE = 8, RATTLE_NOISE = 4;

    function slide(n, door, o) {
        var goal = door.open ? 1 : 0;
        if (door.at === goal) return;
        var step = state.dt / o.seconds;
        door.at = door.open ? Math.min(1, door.at + step) : Math.max(0, door.at - step);
        place(n, door, o);
    }

    // Slid by o.slide, or swung about the node itself (hinge) as far as it is open.
    function place(n, door, o) {
        if (!o.hinge) {
            node.setPos(+n, door.shut[0] + o.slide[0] * door.at, door.shut[1] + o.slide[1] * door.at,
                        door.shut[2] + o.slide[2] * door.at);
            return;
        }
        var half = o.hinge.degrees * door.at * Math.PI / 360, s = Math.sin(half), c = Math.cos(half);
        var x = o.hinge.axis === "x" ? s : 0, y = o.hinge.axis === "x" || o.hinge.axis === "z" ? 0 : s;
        var z = o.hinge.axis === "z" ? s : 0, q = door.turned;
        node.setRot(+n, c * q[0] + x * q[3] + y * q[2] - z * q[1],
                    c * q[1] - x * q[2] + y * q[3] + z * q[0],
                    c * q[2] + x * q[1] - y * q[0] + z * q[3],
                    c * q[3] - x * q[0] - y * q[1] - z * q[2]);
    }

    // As the last visit left it; a door once opened stays unlocked.
    function restoreDoor(n, o) {
        var was = kit.keep(n);
        var door = { open: !!(was && was.open), unlocked: !!was, at: 0, shut: node.getPos(+n),
                     turned: node.getRot(+n) };
        if (door.open) {
            door.at = 1;
            place(n, door, o);
        }
        return door;
    }

    // A kinematic body that slides by opts.slide metres, or swings about its node with
    // opts.hinge {axis: "x"|"y"|"z", degrees}: a swing door, or a hatch about "x" (the node
    // at the hinge, the panel below it). opts.needs: the item that unlocks it, once; with
    // opts.hold that is prying it open. Returns true while open.
    kit.door = function (n, opts) {
        var o = kit.options(opts, { slide: [0, 3, 0], hinge: null, seconds: 0.8, needs: null, locked: null,
                                    hold: 0, open: "Open door", close: "Close door" });
        var door = doors[+n] || (doors[+n] = restoreDoor(n, o));
        var outcome = kit.usable(n, { text: door.open ? o.close : o.open, hold: o.hold,
                                      needs: door.unlocked ? null : o.needs, locked: o.locked });
        if (outcome === "used") {
            door.open = !door.open;
            door.unlocked = true;
            kit.keep(n, { open: door.open });
            kit.noise(door.shut, DOOR_NOISE, "door");
        }
        if (outcome === "locked") kit.noise(door.shut, RATTLE_NOISE, "rattle");
        slide(n, door, o);
        return door.open;
    };

    // A switch. opts.flag: kit.flag(name) follows it. Returns true while on.
    kit.lever = function (n, opts) {
        var o = kit.options(opts, { flag: null, on: false, hold: 0, needs: null, locked: null,
                                    text: "Switch" });
        if (levers[+n] === undefined) {
            var was = kit.keep(n);
            levers[+n] = was === undefined ? o.on : was;
            if (o.flag) kit.flag(o.flag, levers[+n]);
        }
        if (kit.usable(n, { text: o.text, hold: o.hold, needs: o.needs, locked: o.locked }) === "used") {
            levers[+n] = kit.keep(n, !levers[+n]);
            if (o.flag) kit.flag(o.flag, levers[+n]);
        }
        return levers[+n];
    };

    // Goes into the inventory as opts.item and leaves the scene. True on that tick.
    // opts.extra: nothing in the game depends on it (a collectable).
    kit.pickup = function (n, opts) {
        var o = kit.options(opts, { item: "item", text: null, hold: 0, extra: false });
        if (kit.keep(n)) {          // taken on an earlier visit
            scene.destroy(+n);
            return false;
        }
        if (kit.usable(n, { text: o.text || "Take " + o.item, hold: o.hold, gives: o.item, extra: o.extra }) !== "used")
            return false;
        kit.give(o.item);
        kit.keep(n, true);
        kit.forget(n);
        scene.destroy(+n);
        return true;
    };
})();
)JS"
