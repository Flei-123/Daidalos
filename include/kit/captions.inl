/* kit.caption, kit.captions, kit.note, kit.say, kit.sound: what can be heard or read, also as
 * words. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var CAPTIONS = "scene-captions", NOTE = "scene-note", MOST = 3, SIZE = 28;

    function running(c, now) { return (now - c.since) * state.dt < c.seconds; }

    // Words for the bottom of the screen, "@key" for the project's language. opts.at (a
    // node or point) and range: only who is that near reads it. opts.speaker names who says it.
    kit.caption = function (text, opts) {
        var o = kit.options(opts, { seconds: 3, at: null, range: 20, speaker: "" });
        var list = kit.shared(CAPTIONS, []).filter(function (c) { return c.text !== text; });
        list.push({ text: text, since: game.tick(), seconds: o.seconds, speaker: o.speaker,
                    at: o.at === null ? null : kit.point(o.at), range: o.range });
        kit.share(CAPTIONS, list.slice(-MOST));
    };

    // Something written to be read: a sheet in the middle of the screen.
    kit.note = function (text, opts) {
        var o = kit.options(opts, { seconds: 8 });
        kit.share(NOTE, { text: text, since: game.tick(), seconds: o.seconds });
    };

    function heard(c, ear) {
        var a = c.at;
        return !a || Math.sqrt((a[0] - ear[0]) * (a[0] - ear[0]) + (a[1] - ear[1]) * (a[1] - ear[1]) +
                               (a[2] - ear[2]) * (a[2] - ear[2])) <= c.range;
    }

    function line(c, i) {
        var size = SIZE * kit.setting("captionSize", 1), plain = !kit.setting("captionBackground", true);
        return ui.row({ id: "caption" + i, class: plain ? "caption bare" : "caption" }, [
            c.speaker ? ui.text({ text: c.speaker, class: "speaker", size: size }) : null,
            ui.text({ text: c.text, class: "caption-text", size: size })
        ]);
    }

    function note() {
        var n = kit.shared(NOTE, null);
        if (!n || !running(n, game.tick())) return;
        ui.show(ui.column({ id: "note", class: "note", anchor: "center" },
                          [ui.text({ text: n.text, class: "note-text" })]));
    }

    // Call every frame on the player.
    kit.captions = function (n) {
        note();
        var list = kit.shared(CAPTIONS, []), now = game.tick();
        if (!list.length) return;
        var live = list.filter(function (c) { return running(c, now); });
        if (live.length !== list.length) kit.share(CAPTIONS, live);
        var ear = node.getPos(+n), seen = live.filter(function (c) { return heard(c, ear); });
        if (seen.length) ui.show(ui.column({ id: "captions", class: "captions", anchor: "bottom" }, seen.map(line)));
    };

    // A line somebody speaks: its words and, where the string table names one under "<key>.sound",
    // the recording in the player's language. `key` as "@voice.0".
    kit.say = function (key, opts) {
        var o = kit.options(opts, { at: null, seconds: 3, range: 20, speaker: "" });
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
