/* kit.clip: plays the clips of a skinned model. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var playing = {};
    var LAST_POSE = 0.001;      // s before the end: a clip starts over at its very end
    var FADE = 0.25;            // s one clip takes to turn into the next
    function call(name, clip, a, b, c) { return typeof __game === "function" ? __game(name, clip, a, b, c) : 0; }
    function started(n, name, once) { return { name: name, once: once, at: 0, length: call("clip.length", name, +n) }; }
    function shown(clip) {
        return clip.once && clip.at >= clip.length - LAST_POSE ? Math.max(0, clip.length - LAST_POSE) : clip.at;
    }

    // Call every frame with the clip it should be in; another name starts that one from its
    // beginning, faded in over `fade` seconds (0 cuts). opts.upper: a second clip for the spine
    // and above. opts.once: stays in the last pose. True when a `once` clip has ended.
    kit.clip = function (n, name, opts) {
        var o = kit.options(opts, { once: false, speed: 1, fade: FADE, upper: "" });
        var all = playing[+n] || (playing[+n] = { now: null, before: null, upper: null, since: 0 });
        var step = state.dt * o.speed;
        if (!all.now || all.now.name !== name) {
            all.before = all.now;
            all.now = started(n, name, o.once);
            all.since = 0;
        } else {
            all.now.at += step;
            all.since += state.dt;
            if (all.before) all.before.at += step;
        }
        call("pose", name, +n, shown(all.now));
        if (all.before && all.since < o.fade) {
            var t = all.since / o.fade;
            call("pose.from", all.before.name, +n, shown(all.before), t * t * (3 - 2 * t));
        } else all.before = null;
        if (!o.upper) all.upper = null;
        else {
            if (!all.upper || all.upper.name !== o.upper) all.upper = started(n, o.upper, false);
            else all.upper.at += step;
            call("pose.upper", o.upper, +n, all.upper.at);
        }
        return o.once && all.now.at >= all.now.length - LAST_POSE;
    };
})();
)JS"
