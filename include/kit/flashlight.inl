/* kit.flashlight: a lamp the player carries, with a battery, a tired flicker and
 * the pattern of its glass (docs/POWER.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;

    function stateOf(n, o) {
        return kit.shared("scene-flashlight-" + n, { on: o.on, left: o.seconds, full: o.intensity });
    }
    // 1, or less for a moment once the battery is nearly empty: the same in every run.
    function tired(n, share, low) {
        if (share >= low) return 1;
        var x = Math.sin((+n + 1) * 12.9898 + Math.floor(__game("tick", "") / 4) * 78.233) * 43758.5453;
        var roll = x - Math.floor(x);
        return roll < 0.35 * (1 - share / low) + 0.05 ? 0.15 : 0.55 + 0.45 * share / low;
    }

    // Call every frame for the lamp node (a spot). Answers {on, battery: 0..1}.
    kit.flashlight = function (lamp, opts) {
        var o = kit.options(opts, { key: "f", seconds: 300, intensity: 3, pattern: 0.8, low: 0.2, on: false });
        var n = +lamp, s = stateOf(n, o);
        if (o.key && kit.pressed(o.key)) s.on = !s.on;
        if (s.on && s.left > 0) s.left = Math.max(0, s.left - state.dt);
        var share = o.seconds > 0 ? s.left / o.seconds : 0;
        var lit = s.on && share > 0;
        node.setNum(n, "light.enabled", lit ? 1 : 0);
        if (lit) {
            node.setNum(n, "light.intensity", o.intensity * tired(n, share, o.low));
            node.setNum(n, "light.pattern", o.pattern);
        }
        kit.share("scene-flashlight-" + n, s);
        return { on: lit, battery: share };
    };
    // A fresh battery, or part of one.
    kit.flashlight.refill = function (lamp, seconds) {
        var key = "scene-flashlight-" + +lamp, s = kit.shared(key, null);
        if (!s) return;
        s.left += seconds;
        kit.share(key, s);
    };
})();
)JS"
