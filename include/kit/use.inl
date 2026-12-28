/* kit.usable (on a thing) and kit.use (on whoever looks): look at it, read the
 * hint, press or hold the key. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var BOARD = "scene-usables";    // {id: spec} of everything that can be used
    var EVENTS = "scene-uses";      // what was just used
    var HOLDING = "scene-holding";  // the thing whose key is being held, and since when
    var KEPT_TICKS = 2;             // every thing runs once within that, whatever the script order
    var published = {}, heard = {}, hands = {};

    // What the scene knows of its things, and one more or a changed one of them. A spec:
    // text, hold, needs (an item or a list), gives, hides, extra; tune, range, key
    // (kit.tuneLock).
    kit.usables = function () { return kit.shared(BOARD, {}); };
    kit.announce = function (n, spec) {
        var text = JSON.stringify(spec);
        if (published[+n] === text) return;
        published[+n] = text;
        var board = kit.usables();
        board[+n] = spec;
        kit.share(BOARD, board);
    };
    // The items a player still lacks for it.
    kit.missing = function (spec) {
        return [].concat(spec.needs || []).filter(function (item) { return !kit.has(item); });
    };

    // Something happened to a thing: "used" or "locked".
    kit.answer = function (n, outcome) {
        var tick = game.tick(), board = kit.shared(EVENTS, { seq: 0, list: [] });
        board.list = board.list.filter(function (e) { return tick - e.tick <= KEPT_TICKS; });
        board.list.push({ seq: ++board.seq, tick: tick, node: +n, outcome: outcome });
        kit.share(EVENTS, board);
    };

    // Call every frame on the thing. "used", "locked" (tried without what it
    // needs) on the tick it happens, else null.
    kit.usable = function (n, opts) {
        kit.announce(n, kit.options(opts, { text: "Use", hold: 0, needs: null, locked: null, gives: null,
                                            hides: false, extra: false }));
        var outcome = null;
        kit.shared(EVENTS, { list: [] }).list.forEach(function (e) {
            if (e.node !== +n || e.seq <= (heard[+n] || 0)) return;
            heard[+n] = e.seq;
            outcome = e.outcome;
        });
        return outcome;
    };

    // It can no longer be used (taken, broken, gone).
    kit.forget = function (n) {
        var board = kit.usables();
        delete board[+n];
        delete published[+n];
        kit.share(BOARD, board);
    };

    // A tune lock is not worked by hand.
    function byHand(board, id) { return board[id] && !board[id].tune; }
    // The thing hit by the ray, or the group it belongs to.
    function owner(board, id) {
        while (id > 0 && !byHand(board, id)) id = +scene.parent(id);
        return id > 0 ? id : null;
    }

    // What the eye rests on: the ray straight ahead first, then the visible
    // thing closest to the middle of the view (a key on the floor is small).
    function gaze(board, eye, facing, o, ignore) {
        var hit = physics.raycast(eye, facing, o.range, { ignore: ignore });
        var direct = hit && hit.node !== null ? owner(board, +hit.node) : null;
        if (direct !== null) return direct;
        var best = null, closest = Math.cos(o.aim * Math.PI / 180);
        for (var key in board) {
            if (!byHand(board, key)) continue;
            var p = node.getPos(+key), d = [p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]];
            var distance = Math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) || 1;
            // A body cannot look down: without a camera only the heading counts.
            var rise = o.from === null ? 0 : d[1];
            var along = (d[0] * facing[0] + rise * facing[1] + d[2] * facing[2]) /
                        (Math.sqrt(d[0] * d[0] + rise * rise + d[2] * d[2]) || 1);
            if (distance > o.range || along < closest) continue;
            if (physics.raycast(eye, d, distance, { ignore: ignore.concat([+key]) })) continue;
            best = +key;
            closest = along;
        }
        return best;
    }

    // Seconds the key has been held on this target; fires once per press.
    function press(hand, target, down, spec, locked) {
        if (!down) { hand.held = 0; hand.armed = true; }
        if (hand.target !== target) { hand.target = target; hand.held = 0; hand.armed = !down; }
        if (!down || !hand.armed || target === null) return false;
        if (!locked && (hand.held += state.dt) < spec.hold) return false;
        hand.armed = false;
        hand.held = 0;
        kit.answer(target, locked ? "locked" : "used");
        return !locked;
    }

    var TEXT = 24, BAR = 200, PLATE = 8;
    function draw(o, spec, locked, progress) {
        var screen = gui.size(), y = screen[1] * 0.72;
        // Apart, because "@key" stands for words only at the start of a text.
        var button = locked ? "" : "[" + o.key.toUpperCase() + "] ";
        var words = locked ? spec.locked || "Locked: needs " + kit.missing(spec).join(", ") : spec.text;
        var before = button ? gui.textWidth(button, TEXT) : 0, x = (screen[0] - before - gui.textWidth(words, TEXT)) / 2;
        // on a plate: white words are lost against snow or a lit wall
        gui.rect(x - PLATE, y - PLATE, before + gui.textWidth(words, TEXT) + 2 * PLATE, TEXT * 1.2 + 2 * PLATE, 0x90101010);
        if (button) gui.text(x, y, button, TEXT);
        gui.text(x + before, y, words, TEXT);
        if (progress <= 0) return;
        gui.rect((screen[0] - BAR) / 2, y + TEXT + 10, BAR, 8, 0x80101010);
        gui.rect((screen[0] - BAR) / 2, y + TEXT + 10, BAR * progress, 8, 0xFFFFFFFF);
    }

    // Seconds the use key has been held on it, 0 when it is not (kit.valve).
    kit.holding = function (n) {
        var now = kit.shared(HOLDING, null);
        return now && now.node === +n && game.tick() - now.tick <= KEPT_TICKS ? now.seconds : 0;
    };

    // Call every frame on the player. opts.from: the node that looks (a camera),
    // default the player itself at opts.eyes above its origin. Returns
    // {target, text, locked, progress, used}; target is null without one.
    kit.use = function (n, opts) {
        var o = kit.options(opts, { from: null, eyes: null, range: 2.5, aim: 25, key: "e", hint: true });
        var from = o.from === null ? +n : +o.from;
        var eye = node.getPos(from), board = kit.usables(), held = kit.heldBy();
        eye[1] += o.eyes !== null ? o.eyes : o.from === null ? 0.5 : 0;
        // Whoever sits in something can only get out of it.
        var target = held ? (board[held.by] ? held.by : null) : gaze(board, eye, kit.facing(from), o, [+n, from]);
        var spec = target === null ? null : board[target];
        var locked = !!spec && kit.missing(spec).length > 0;
        var hand = hands[+n] || (hands[+n] = { target: null, held: 0, armed: true });
        var used = press(hand, target, input.key(o.key), spec, locked);
        if (hand.held > 0) kit.share(HOLDING, { node: target, seconds: hand.held, tick: game.tick() });
        var progress = spec && spec.hold > 0 ? Math.min(1, hand.held / spec.hold) : 0;
        if (spec && o.hint) draw(o, spec, locked, progress);
        return { target: target, text: spec ? spec.text : null, locked: locked,
                 progress: progress, used: used };
    };
})();
)JS"
