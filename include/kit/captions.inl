/* kit.caption, kit.captions, kit.sound: what can be heard, also as words. Part of
 * DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var CAPTIONS = "scene-captions", MOST = 3, TEXT = 24, LINE = 34, PAD = 10;

    // Words for the bottom of the screen, "@key" for the project's language. opts.at (a
    // node or point) and range: only who is that near reads it.
    kit.caption = function (text, opts) {
        var o = kit.options(opts, { seconds: 3, at: null, range: 20 });
        var list = kit.shared(CAPTIONS, []).filter(function (c) { return c.text !== text; });
        list.push({ text: text, since: game.tick(), seconds: o.seconds,
                    at: o.at === null ? null : kit.point(o.at), range: o.range });
        kit.share(CAPTIONS, list.slice(-MOST));
    };

    // Call every frame on the player.
    kit.captions = function (n) {
        var list = kit.shared(CAPTIONS, []), now = game.tick(), ear = node.getPos(+n);
        if (!list.length) return;
        var screen = gui.size(), y = screen[1] - 60;
        var live = list.filter(function (c) { return (now - c.since) * state.dt < c.seconds; });
        if (live.length !== list.length) kit.share(CAPTIONS, live);
        for (var i = live.length - 1; i >= 0; i--) {
            var c = live[i], a = c.at;
            if (a && Math.sqrt((a[0] - ear[0]) * (a[0] - ear[0]) + (a[1] - ear[1]) * (a[1] - ear[1]) +
                               (a[2] - ear[2]) * (a[2] - ear[2])) > c.range) continue;
            var width = gui.textWidth(c.text, TEXT);
            gui.rect((screen[0] - width) / 2 - PAD, y - 4, width + 2 * PAD, LINE, 0xA0101010);
            gui.text((screen[0] - width) / 2, y, c.text, TEXT);
            y -= LINE + 4;
        }
    };

    // A line somebody speaks: its words and, where the string table names one under "<key>.sound",
    // the recording in the player's language. `key` as "@voice.0".
    kit.say = function (key, opts) {
        var o = kit.options(opts, { at: null, seconds: 3, range: 20 });
        if (o.at === null) audio.play(key + ".sound");
        else { var p = kit.point(o.at); audio.play3d(key + ".sound", p[0], p[1], p[2]); }
        kit.caption(key, o);
    };

    // The one way to make a noise that counts: heard by the player (opts.play, an event of
    // the sound bank), by creatures (radius) and read by whoever plays without sound.
    kit.sound = function (n, opts) {
        var o = kit.options(opts, { play: "", radius: 0, kind: "noise", caption: "", seconds: 3 });
        var p = kit.point(n);
        if (o.play) audio.play3d(o.play, p[0], p[1], p[2]);
        if (o.radius) kit.noise(n, o.radius, o.kind);
        if (o.caption) kit.caption(o.caption, { at: p, range: o.radius || 20, seconds: o.seconds });
    };
})();
)JS"
