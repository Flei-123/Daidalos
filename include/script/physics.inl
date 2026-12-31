/* physics.*: questions about the world. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var list = typeof __game_list === "function" ? __game_list : function () { return null; };

    // [x, y, z], or anything with x, y and z (self.position).
    function xyz(v) { return v.x === undefined ? v : [v.x, v.y, v.z]; }

    // Nearest hit along direction, or null. `node` is null for what has none.
    // options: ignore (a node or a list, each with its children), sensors
    // (true: triggers stop the ray too), fixed (true: only what physics cannot push does).
    function raycast(from, direction, maxDistance, options) {
        var o = options || {}, a = xyz(from), d = xyz(direction);
        var ignored = o.ignore === undefined || o.ignore === null ? [] : [].concat(o.ignore);
        var args = ["raycast", "", a[0], a[1], a[2], d[0], d[1], d[2],
                    maxDistance === undefined ? 1000 : maxDistance, (o.sensors ? 0 : 1) + (o.fixed ? 2 : 0)];
        var hit = list.apply(null, args.concat(ignored.map(Number)));
        if (!hit) return null;
        return { node: hit[0] ? __wrapSelf(hit[0]) : null, distance: hit[1],
                 point: [hit[2], hit[3], hit[4]], normal: [hit[5], hit[6], hit[7]] };
    }

    // Order of daigame::Matter.
    var MATTERS = ["metal", "wood", "stone", "earth", "snow"];

    // What a node is made of for touches (docs/TOUCH.md), null: the bare world.
    function matter(n) {
        var found = list("matter", "", n === null || n === undefined ? 0 : Number(n));
        return found ? MATTERS[found[0]] : "";
    }

    // Radians the floor under a node has turned it since last asked: add it to a
    // heading a script keeps itself (the body is turned already).
    function groundTurn(n) {
        var found = list("groundTurn", "", Number(n));
        return found ? found[0] : 0;
    }

    // Metres a walker (body.setVel) came in the last tick, [x, y, z], without what its floor moved. A wall
    // in the way shows here; body.getVel still says what the script asked for.
    function moved(n) {
        return list("moved", "", Number(n)) || [0, 0, 0];
    }

    // What stands on a node right now: how many, and their walking speed summed.
    function load(n) {
        var found = list("load", "", Number(n));
        return found ? { count: found[0], speed: found[1] } : { count: 0, speed: 0 };
    }

    globalThis.physics = { raycast: raycast, matter: matter, groundTurn: groundTurn, moved: moved, load: load };
})();
)JS"
