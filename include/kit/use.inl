/* kit.usable (on a thing) and kit.use (on whoever looks): look at it, read the
 * hint, press or hold the key. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var BOARD = "scene-usables";    // {id: spec} of everything that can be used
    var EVENTS = "scene-uses";      // what was just used
    var KEPT_TICKS = 2;             // every thing runs once within that, whatever the script order
    var published = {}, heard = {}, hands = {};

    function post(node, outcome) {
        var tick = game.tick(), board = kit.shared(EVENTS, { seq: 0, list: [] });
        board.list = board.list.filter(function (e) { return tick - e.tick <= KEPT_TICKS; });
        board.list.push({ seq: ++board.seq, tick: tick, node: node, outcome: outcome });
        kit.share(EVENTS, board);
    }

    // Call every frame on the thing. "used", "locked" (tried without what it
    // needs) on the tick it happens, else null.
    kit.usable = function (n, opts) {
        var o = kit.options(opts, { text: "Use", hold: 0, needs: null, locked: null, gives: null });
        var spec = JSON.stringify(o);
        if (published[+n] !== spec) {
            published[+n] = spec;
            var board = kit.shared(BOARD, {});
            board[+n] = o;
            kit.share(BOARD, board);
        }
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
        var board = kit.shared(BOARD, {});
        delete board[+n];
        delete published[+n];
        kit.share(BOARD, board);
    };

    // The thing hit by the ray, or the group it belongs to.
    function owner(board, id) {
        while (id > 0 && !board[id]) id = +scene.parent(id);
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
        post(target, locked ? "locked" : "used");
        return !locked;
    }

    var TEXT = 24, BAR = 200;
    function draw(o, spec, locked, progress) {
        var screen = gui.size(), y = screen[1] * 0.72;
        var line = locked ? spec.locked || "Locked: needs " + spec.needs
                          : "[" + o.key.toUpperCase() + "] " + spec.text;
        gui.text(screen[0] / 2 - line.length * TEXT * 0.25, y, line, TEXT);
        if (progress <= 0) return;
        gui.rect((screen[0] - BAR) / 2, y + TEXT + 10, BAR, 8, 0x80101010);
        gui.rect((screen[0] - BAR) / 2, y + TEXT + 10, BAR * progress, 8, 0xFFFFFFFF);
    }

    // Call every frame on the player. opts.from: the node that looks (a camera),
    // default the player itself at opts.eyes above its origin. Returns
    // {target, text, locked, progress, used}; target is null without one.
    kit.use = function (n, opts) {
        var o = kit.options(opts, { from: null, eyes: null, range: 2.5, aim: 25, key: "e", hint: true });
        var from = o.from === null ? +n : +o.from;
        var eye = node.getPos(from), board = kit.shared(BOARD, {});
        eye[1] += o.eyes !== null ? o.eyes : o.from === null ? 0.5 : 0;
        var target = gaze(board, eye, kit.facing(from), o, [+n, from]);
        var spec = target === null ? null : board[target];
        var locked = !!(spec && spec.needs && !kit.has(spec.needs));
        var hand = hands[+n] || (hands[+n] = { target: null, held: 0, armed: true });
        var used = press(hand, target, input.key(o.key), spec, locked);
        var progress = spec && spec.hold > 0 ? Math.min(1, hand.held / spec.hold) : 0;
        if (spec && o.hint) draw(o, spec, locked, progress);
        return { target: target, text: spec ? spec.text : null, locked: locked,
                 progress: progress, used: used };
    };
})();
)JS"
