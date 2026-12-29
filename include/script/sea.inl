/* water.*, storm.*: the surface of the water and the weather (src/game/sea/).
 * Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var list = typeof __game_list === "function" ? __game_list : function () { return null; };
    var call = typeof __game === "function" ? __game : function () { return 0; };

    // The water above (or below) a place now, waves included: { y, rise, drift: [x, z] },
    // metres and metres per second. null: there is no water.
    function at(x, z) {
        var w = list("water.at", "", x, z);
        return w ? { y: w[0], rise: w[1], drift: [w[2], w[3]] } : null;
    }
    function height(x, z) {
        var w = list("water.at", "", x, z);
        return w ? w[0] : null;
    }

    // Metres a place [x, y, z] is below the surface, of a room or of the open water;
    // negative above it, null where there is no water.
    function depth(place) {
        var d = list("water.depth", "", place[0], place[1], place[2]);
        return d ? d[0] : null;
    }
    // Metres of water above the floor of a room; with `metres` it is set.
    function room(n, metres) {
        if (metres !== undefined) call("water.fill", "", +n, metres);
        return call("water.room", "", +n);
    }
    // A door, hatch or leak now: { flow: m^3/s from a to b, load: newtons, held }.
    function opening(n) {
        var o = list("water.opening", "", +n);
        return o ? { flow: o[0], load: o[1], held: o[2] === 1 } : null;
    }

    function strength() { return call("storm.strength", ""); }
    // To another strength, 0 (calm) .. 1 (hurricane), within `seconds`. false: the scene
    // has no storm node.
    function blend(to, seconds) { return call("storm.blend", "", to, seconds || 0) === 1; }
    // Metres per second, gusts included; at a place [x, y, z] what is left of it under a roof.
    function wind(place) {
        return place ? list("storm.wind", "", place[0], place[1], place[2]) : list("storm.wind", "");
    }
    // Lightning above this place now, its thunder follows.
    function strike(x, z) { return call("storm.strike", "", x, z) === 1; }

    globalThis.water = { at: at, height: height, depth: depth, room: room, opening: opening };
    globalThis.storm = { strength: strength, blend: blend, wind: wind, strike: strike };
})();
)JS"
