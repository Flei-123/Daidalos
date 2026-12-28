/* kit.whistle, kit.tuneLock, kit.clue: locks that answer to a pattern of short and long
 * notes, 's' and 'l'. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var PLAYED = "scene-tune";
    var KEPT_NOTES = 8;
    var DOT = 12, BAR = 40, GAP = 10, DIM = 0x60FFFFFF, BRIGHT = 0xFFFFFFFF;
    var mouths = {}, locks = {};

    // Notes as dots and bars around x; the first `lit` of them bright. `id` tells apart two
    // tunes shown at once.
    kit.drawTune = function (x, y, tune, lit, id) {
        var width = -GAP, i, ops = [];
        for (i = 0; i < tune.length; i++) width += (tune[i] === "l" ? BAR : DOT) + GAP;
        for (x -= width / 2, i = 0; i < tune.length; i++) {
            var w = tune[i] === "l" ? BAR : DOT;
            ops.push(["rect", x, y, w, DOT, i < lit ? BRIGHT : DIM, DOT / 2]);
            x += w + GAP;
        }
        ui.show(ui.draw({ id: id || "tune", width: "100%", height: "100%", ops: ops }));
    };

    function ends(notes, tune) { return notes.slice(-tune.length) === tune; }
    // How much of the tune the notes end with.
    function begun(notes, tune) {
        for (var n = Math.min(notes.length, tune.length); n > 0; n--)
            if (ends(notes, tune.slice(0, n))) return n;
        return 0;
    }
    // The nearest lock in range whose tune the player has learnt.
    function known(n) {
        var board = kit.usables(), best = null, nearest = 1e9;
        for (var key in board) {
            var spec = board[key];
            if (!spec.tune || kit.missing(spec).length) continue;
            var d = kit.distance(n, +key);
            if (d <= spec.range && d < nearest) { best = spec; nearest = d; }
        }
        return best;
    }
    function draw(mouth, lock) {
        var screen = ui.viewport(), y = screen[1] * 0.84;
        if (lock) kit.drawTune(screen[0] / 2, y, lock.tune, begun(mouth.notes, lock.tune));
        else kit.drawTune(screen[0] / 2, y, mouth.notes, mouth.notes.length);
    }

    // Call every frame on the player. A tap is a short, quiet note, holding the key a long,
    // loud one; after opts.pause seconds the next note begins a new tune. Each is a noise
    // creatures hear. opts.item: what the player must carry. Answers {note, notes}, note on
    // the tick it was blown, else null.
    kit.whistle = function (n, opts) {
        var o = kit.options(opts, { key: "f", item: null, long: 0.35, pause: 1.2, quiet: 7, loud: 22,
                                    shortSound: "", longSound: "", hint: true });
        var mouth = mouths[+n] || (mouths[+n] = { notes: "", held: 0, idle: 0, seq: 0 });
        if (o.item && !kit.has(o.item)) return { note: null, notes: "" };
        var note = null;
        if (input.key(o.key) || input.key("pad-y")) {
            mouth.held += state.dt;
            mouth.idle = 0;
        } else if (mouth.held > 0) {
            note = mouth.held < o.long ? "s" : "l";
            mouth.held = 0;
            mouth.notes = (mouth.notes + note).slice(-KEPT_NOTES);
            var sound = note === "s" ? o.shortSound : o.longSound, at = node.getPos(+n);
            kit.share(PLAYED, { seq: ++mouth.seq, notes: mouth.notes, at: at });
            kit.noise(n, note === "s" ? o.quiet : o.loud, "whistle");
            if (sound) audio.play3d(sound, at[0], at[1], at[2]);
        } else if ((mouth.idle += state.dt) > o.pause) {
            mouth.notes = "";
        }
        if (o.hint) draw(mouth, known(n));
        return { note: note, notes: mouth.notes };
    };

    // Opens for good when its tune is blown within opts.range metres. opts.needs: what a
    // player has to have to know that (the whistle, a kit.clue); it is not asked for, it
    // tells the playtest bot and the help on screen. True while open.
    kit.tuneLock = function (n, opts) {
        var o = kit.options(opts, { tune: "sl", range: 10, needs: null, flag: null, key: "f" });
        var lock = locks[+n] || (locks[+n] = { open: !!kit.keep(n), heard: 0 });
        if (lock.open) { if (o.flag) kit.flag(o.flag, true); return true; }
        kit.announce(n, { tune: o.tune, range: o.range, needs: o.needs, key: o.key });
        var played = kit.shared(PLAYED, null);
        if (!played || played.seq === lock.heard) return false;
        lock.heard = played.seq;
        var p = node.getPos(+n), d = [p[0] - played.at[0], p[1] - played.at[1], p[2] - played.at[2]];
        if (!ends(played.notes, o.tune) || Math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) > o.range) return false;
        lock.open = kit.keep(n, true);
        kit.answer(n, "used");
        kit.forget(n);
        if (o.flag) kit.flag(o.flag, true);
        return true;
    };

    // A picture, a music box: used, it gives opts.item, the knowledge of a tune, and
    // shows its notes for a while. True while it shows them.
    var SHOWN_SECONDS = 4, shown = {};
    kit.clue = function (n, opts) {
        var o = kit.options(opts, { tune: "sl", item: "tune", text: "Look" });
        shown[+n] = Math.max(0, (shown[+n] || 0) - state.dt);
        if (kit.usable(n, { text: o.text, gives: o.item }) === "used") {
            kit.give(o.item);
            shown[+n] = SHOWN_SECONDS;
        }
        if (!shown[+n]) return false;
        var screen = ui.viewport();
        kit.drawTune(screen[0] / 2, screen[1] * 0.4, o.tune, o.tune.length, "clue-tune");
        return true;
    };
})();
)JS"
