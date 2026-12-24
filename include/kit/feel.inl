/* kit.hit: the usual answer to a hit, in one call. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    // opts.sound is an event of the project's sound bank; 0 or "" leaves a part out.
    kit.hit = function (n, opts) {
        var o = kit.options(opts, { freeze: 4, shake: 0.25, burst: "hit", sound: "" });
        var p = node.getPos(+n);
        if (o.freeze) game.freeze(o.freeze);
        if (o.shake) game.shake(o.shake);
        if (o.burst) game.burst(o.burst, p[0], p[1], p[2]);
        if (o.sound) audio.play3d(o.sound, p[0], p[1], p[2]);
    };
})();
)JS"
