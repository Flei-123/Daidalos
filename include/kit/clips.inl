/* kit.clip: plays the clips of a skinned model. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var playing = {};
    var LAST_POSE = 0.001;      // s before the end: a clip starts over at its very end
    function call(name, clip, a, b) { return typeof __game === "function" ? __game(name, clip, a, b) : 0; }

    // Call every frame with the clip it should be in; another name starts that one from its
    // beginning. opts.once: stays in the last pose. True when a `once` clip has ended.
    kit.clip = function (n, name, opts) {
        var o = kit.options(opts, { once: false, speed: 1 });
        var now = playing[+n];
        if (!now || now.name !== name) now = playing[+n] = { name: name, at: 0, length: call("clip.length", name, +n) };
        else now.at += state.dt * o.speed;
        var ended = o.once && now.at >= now.length - LAST_POSE;
        call("pose", name, +n, ended ? Math.max(0, now.length - LAST_POSE) : now.at);
        return ended;
    };
})();
)JS"
