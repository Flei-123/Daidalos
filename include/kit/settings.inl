/* kit.setting, kit.settings: what a player chooses once, kept on the disk. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    // On the disk for the next start, in the run for the behaviours: they ask every frame.
    var DISK = "settings", RUN = "run-settings";
    var DEFAULTS = { language: "", quality: "high", resolution: "auto", bounce: "auto", brightness: 0, fullscreen: true,
                     volume: 1, music: 1, mouse: 1,
                     textSize: 1, captionSize: 1, captionBackground: true, reducedMotion: false };

    kit.setting = function (name, fallback) {
        var chosen = kit.shared(RUN, null);
        return chosen && chosen[name] !== undefined ? chosen[name] : fallback;
    };

    // Only what the game or the player chose is set: everything else stays as the scene authored it.
    function apply(own) {
        var effects = {};
        if (own.language) game.language(own.language);
        if (own.quality !== undefined) effects.quality = own.quality;
        if (own.resolution !== undefined) effects.resolution = own.resolution;
        if (own.bounce !== undefined) effects.bounce = own.bounce;
        if (own.brightness !== undefined) effects.gamma = own.brightness;
        if (Object.keys(effects).length) fx.set(effects);
        if (own.volume !== undefined) game.volume("all", own.volume);
        if (own.music !== undefined) game.volume("music", own.music);
        game.fullscreen(kit.setting("fullscreen"));
        if (own.textSize !== undefined) game.textSize(own.textSize);
        if (own.reducedMotion !== undefined) game.reducedMotion(own.reducedMotion);
    }

    function share(own) {
        kit.share(RUN, kit.options(own, DEFAULTS));
        apply(own);
    }

    // Reads and applies them; call when a scene starts. `defaults` is what this game begins with.
    kit.loadSettings = function (defaults) {
        var own = {}, disk = kit.shared(DISK, {});
        [defaults || {}, disk].forEach(function (from) {
            for (var name in from) own[name] = from[name];
        });
        share(own);
    };
    kit.choose = function (name, value) {
        var disk = kit.shared(DISK, {});
        disk[name] = value;
        kit.share(DISK, disk);
        var chosen = kit.shared(RUN, null) || DEFAULTS;
        chosen[name] = value;
        kit.share(RUN, chosen);
        var own = {};
        own[name] = value;
        apply(own);
    };
})();
)JS"
