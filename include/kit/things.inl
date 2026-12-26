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
        node.setPos(+n, door.shut[0] + o.slide[0] * door.at, door.shut[1] + o.slide[1] * door.at,
                    door.shut[2] + o.slide[2] * door.at);
    }

    // As the last visit left it; a door once opened stays unlocked.
    function restoreDoor(n, o) {
        var was = kit.keep(n);
        var door = { open: !!(was && was.open), unlocked: !!was, at: 0, shut: node.getPos(+n) };
        if (door.open) {
            door.at = 1;
            node.setPos(+n, door.shut[0] + o.slide[0], door.shut[1] + o.slide[1], door.shut[2] + o.slide[2]);
        }
        return door;
    }

    // A kinematic body that slides by opts.slide metres. opts.needs: the item
    // that unlocks it, once. Returns true while open.
    kit.door = function (n, opts) {
        var o = kit.options(opts, { slide: [0, 3, 0], seconds: 0.8, needs: null, locked: null,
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
