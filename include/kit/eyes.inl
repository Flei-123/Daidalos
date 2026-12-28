/* kit.eyes: eyes that get used to light and dark (docs/POWER.md). Native,
 * src/game/game_eyes.cpp. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    // Call with the node the player looks from, once is enough per run; strength 0
    // switches it off. Films leave it off unless `films` asks. Answers the exposure gain.
    kit.eyes = function (n, opts) {
        var o = kit.options(opts, { strength: 1, dark: 5, bright: 0.6, films: false });
        return __game("eyes", "", +n, o.strength, o.dark, o.bright, o.films ? 1 : 0);
    };
})();
)JS"
