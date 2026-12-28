/* kit.powered and kit.power: the power grid (docs/POWER.md). The grid itself is
 * native, src/game/power/. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var call = function (what, n) { return __game(what, "", +n); };

    // Whether a node has power; what is not on the grid always has. A behaviour
    // that wants to hear about changes defines powerChanged().
    kit.powered = function (n) { return call("powered", n) === 1; };
    kit.power = {
        level: function (n) { return call("power_level", n); },
        tripped: function (n) { return call("power_tripped", n) === 1; },
        reset: function (n) { call("power_reset", n); },
        demand: function (n) { return call("power_demand", n); },
        battery: function (n) { return call("power_battery", n); },
        // switching and rerouting are plain node values
        set: function (n, on) { node.setNum(+n, "power.off", on ? 0 : 1); },
        route: function (n, from) { node.setStr(+n, "power.from", from); }
    };
})();
)JS"
