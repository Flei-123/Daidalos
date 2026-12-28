/* kit.cutscene: a film file (docs/FILM.md "In the game") played in the running
 * game. Native, src/game/game_cutscene.cpp. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var BAR = 160, THICK = 6;    // the skip bar, in UI pixels

    function text(bytes) {
        var out = "";
        for (var i = 0; i < bytes.length; i++) out += "%" + (bytes[i] < 16 ? "0" : "") + bytes[i].toString(16);
        return decodeURIComponent(out);
    }
    function status() {
        var s = __game_list("cutscene_status", "");
        return { playing: s[0] === 1, done: s[1] === 1, time: s[2], length: s[3], shot: s[4], held: s[5],
                 skipping: s[6] === 1 };
    }
    // Words go to the captions (a "@key" also speaks, kit.say), events to the sound bank.
    function tell(kind, index) {
        var c = __game_list("cutscene_cue", "", kind, index);
        if (kind === 1) { audio.play(text(c.slice(2)), c[0], c[1]); return; }
        var words = text(c.slice(1));
        if (words.charAt(0) === "@") kit.say(words, { seconds: c[0] });
        else kit.caption(words, { seconds: c[0] });
    }
    // The player turns with the picture, so that the eyes it gets back look the same way.
    function face(player) {
        var v = __game_list("camera_view", "");
        var x = v[3] - v[0], y = v[4] - v[1], z = v[5] - v[2];
        kit.share("scene-look-" + +player, [Math.atan2(-x, -z), Math.atan2(y, Math.sqrt(x * x + z * z))]);
    }

    kit.cutscene = {
        // opts.skip: the key that skips when held opts.hold seconds, "" = none.
        play: function (path, opts) {
            var o = kit.options(opts, { skip: "space", hold: 1 });
            __game("cutscene_skip", o.skip, o.hold);
            return __game("cutscene_play", path) === 1;
        },
        stop: function () { __game("cutscene_stop", ""); },
        status: status,
        // Where the picture is looking from now: {eye, look, fov, roll}.
        view: function () {
            var v = __game_list("camera_view", "");
            return { eye: v.slice(0, 3), look: v.slice(3, 6), fov: v[6], roll: v[7] };
        },
        // Call every frame of one behaviour: captions, sounds, the skip bar. opts.player is
        // the node of kit.firstPerson.
        update: function (opts) {
            var o = kit.options(opts, { player: null }), s = status();
            if (!s.playing) return s;
            var due = __game_list("cutscene_due", "") || [];
            for (var i = 0; i < due.length; i += 2) tell(due[i], due[i + 1]);
            if (o.player !== null) face(o.player);
            if (s.held > 0 && !s.skipping)
                ui.show(ui.column({ id: "cutscene-skip", anchor: "bottom-right", x: -30, y: -30 },
                                  [ui.progress({ value: s.held, width: BAR, height: THICK })]));
            return s;
        }
    };
})();
)JS"
