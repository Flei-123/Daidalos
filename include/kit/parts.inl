/* kit.parts: scene files that load while the game runs (docs/STREAMING.md).
 * Native, src/game/parts/. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var STAGES = { "-1": "failed", "0": "gone", "1": "loading", "2": "ready" };
    // By the name of the anchor node. load and unload hold until auto() gives the
    // part back to its reach; what changed in it is remembered for the run.
    kit.parts = {
        load: function (name) { __game("part.load", name); },
        unload: function (name) { __game("part.unload", name); },
        auto: function (name) { __game("part.auto", name); },
        state: function (name) { return STAGES[__game("part.state", name)]; },
        ready: function (name) { return __game("part.state", name) === 2; }
    };
})();
)JS"
