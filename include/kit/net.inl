/* kit.net: co-op rooms joined by a lobby code (docs/NETWORK.md). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var STATES = ["off", "searching", "hosting", "joined", "failed"];
    var REACH = 3.5;        // m from a thing that the host still accepts a guest's use

    function pose(n) { return node.getPos(+n).concat(node.getRot(+n)); }
    function place(n, p) {
        node.setPos(+n, p[0], p[1], p[2]);
        node.setRot(+n, p[3], p[4], p[5], p[6]);
        body.setVel(+n, 0, 0, 0);
    }
    function call(name, text, values) { return __game.apply(null, [name, text].concat(values)); }
    function list(name, text, values) { return __game_list.apply(null, [name, text].concat(values || [])); }
    // lag, jitter in ms and loss in percent are for tests.
    function open(what, code, opts) {
        var o = kit.options(opts, { address: "", lag: 0, jitter: 0, loss: 0, seed: 1, port: 0, delay: 0.12 });
        var text = (code || "") + (o.address ? "@" + o.address : "");
        return call(what, text, [o.lag / 1000, o.jitter / 1000, o.loss / 100, o.seed, o.port, o.delay]) === 1;
    }

    var net = kit.net = {};
    // Opens a room; answers its code, null when the network cannot be used.
    net.host = function (opts) { return open("net.host", opts && opts.code, opts) ? net.code() : null; };
    // Asks the LAN (or opts.address) for the room; watch net.status() for "joined".
    net.join = function (code, opts) { return open("net.join", code, opts); };
    net.leave = function () { __game("net.leave", ""); };
    net.status = function () { return STATES[__game("net.state", "")]; };
    net.code = function () {
        var letters = list("net.code", "");
        return letters ? String.fromCharCode.apply(null, letters) : null;
    };
    net.isHost = function () { return net.status() === "hosting"; };
    net.isGuest = function () { return net.status() === "joined"; };
    net.me = function () { return __game("net.slot", ""); };
    net.here = function (slot) { return (__game("net.players", "") >> slot & 1) === 1; };
    net.clock = function () { return __game("net.clock", ""); };
    net.port = function () { return __game("net.port", ""); };
    // The moment, on its sender's clock, that the avatar of a slot shows.
    net.shown = function (slot) { return __game("net.shown", "", slot); };

    // Every frame on the own player, after it moved.
    net.player = function (n) {
        var back = list("net.player", "", [+n].concat(pose(n)));
        if (back) place(n, back);
    };
    // Every frame on the player node of another slot. False while nothing is known of it.
    net.avatar = function (n, slot) {
        var seen = list("net.avatar", "", [+n, slot].concat(pose(n)));
        if (seen) place(n, seen);
        return !!seen;
    };
    // Every frame on a thing both sides see move: the host's is the true one.
    net.sync = function (n) {
        var seen = list("net.sync", "", [+n].concat(pose(n)));
        if (seen) place(n, seen);
    };
    // kit.usable for a shared thing: "used" arrives on the host only, whoever pressed.
    net.usable = function (n, opts) {
        var outcome = kit.usable(n, opts);
        if (net.isGuest()) {
            if (outcome === "used") __game("net.request", "", +n);
            return outcome === "used" ? null : outcome;
        }
        return __game("net.take", "", +n, opts && opts.reach || REACH) === 1 ? "used" : outcome;
    };
    // A number or yes/no the host tells everybody (a score, a door that is open).
    net.set = function (key, value) { __game("net.set", key, +value); };
    net.get = function (key, fallback) {
        var value = list("net.get", key);
        if (value) return value[0];
        return fallback === undefined ? null : fallback;
    };
})();
)JS"
