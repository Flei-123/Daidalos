/* kit.enemy: patrol, investigate, chase, search, give up. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var brains = {};

    var DEFAULTS = {
        target: null, route: null,
        speed: 1.8, chaseSpeed: 3.5, reach: 1.2,
        sight: 12, fov: 110, eyes: 0.5, near: 1.2, notice: 0.25, hearing: 1,
        memory: 1,          // s it still knows where the target went
        lookTime: 2,        // s spent looking around at a noise
        searchTime: 8       // s of searching before giving up
    };

    function become(b, state, spot) {
        if (spot) b.spot = spot.slice();
        if (b.state === state) return;
        b.state = state;
        b.time = 0;
        b.waited = 0;
        b.probe = 0;
    }

    function perceive(n, o, b) {
        var sees = !!o.target && +o.target > 0 &&
                   kit.sees(n, o.target, { range: o.sight, fov: o.fov, eyes: o.eyes, near: o.near });
        var noise = kit.hears(n, b.ear, { hearing: o.hearing, eyes: o.eyes });
        if (sees) {
            b.glimpse += state.dt;
            b.unseen = 0;
            var certain = b.glimpse >= o.notice || b.state === "chase" || b.state === "search";
            become(b, certain ? "chase" : "investigate", node.getPos(+o.target));
        } else {
            b.glimpse = 0;
            b.unseen += state.dt;
            if (noise && b.state !== "chase") become(b, b.state === "search" ? "search" : "investigate", noise.at);
        }
        return sees;
    }

    function lookAround(n, b) {
        var f = kit.facing(n);
        kit.halt(n);
        kit.turn(n, Math.atan2(-f[0], -f[2]) + 2.5 * state.dt, 0);
        b.waited += state.dt;
    }

    // The places tried after the last known one: a ring around it.
    function probePoint(b) {
        if (b.probe === 0) return b.spot;
        var angle = b.probe * 2.4;      // golden angle, never twice the same way
        return nav.nearest([b.spot[0] + Math.cos(angle) * 3, b.spot[1], b.spot[2] + Math.sin(angle) * 3]) || b.spot;
    }

    var ACT = {
        patrol: function (n, o, b) {
            if (!o.route || !o.route.length) return kit.halt(n);
            if (kit.goTo(n, o.route[b.leg % o.route.length], { speed: o.speed }) !== "going") b.leg++;
        },
        investigate: function (n, o, b) {
            if (kit.goTo(n, b.spot, { speed: o.speed, reach: 0.8 }) === "going") return;
            lookAround(n, b);
            if (b.waited >= o.lookTime) become(b, "giveup");
        },
        chase: function (n, o, b, sees) {
            if (sees || b.unseen < o.memory) b.spot = node.getPos(+o.target);
            else return become(b, "search");
            kit.goTo(n, b.spot, { speed: o.chaseSpeed, reach: o.reach });
        },
        search: function (n, o, b) {
            if (b.time >= o.searchTime) return become(b, "giveup");
            if (kit.goTo(n, probePoint(b), { speed: o.chaseSpeed * 0.7, reach: 0.8 }) === "going") return;
            lookAround(n, b);
            if (b.waited >= 1) { b.probe++; b.waited = 0; }
        },
        giveup: function (n, o, b) {
            var back = o.route && o.route.length ? o.route[b.leg % o.route.length] : b.home;
            if (kit.goTo(n, back, { speed: o.speed }) !== "going") become(b, "patrol");
        }
    };

    // Call every frame. opts: target (node), route ([[x, y, z], ...]) and the
    // values in DEFAULTS. Returns { state, changed, sees, reached, spot }.
    kit.enemy = function (n, opts) {
        var o = kit.options(opts, DEFAULTS);
        var b = brains[+n] || (brains[+n] = { state: "patrol", spot: null, time: 0, waited: 0, probe: 0,
                                              leg: 0, glimpse: 0, unseen: 0, ear: {}, home: node.getPos(+n) });
        var before = b.state;
        var sees = perceive(n, o, b);
        ACT[b.state](n, o, b, sees);
        b.time += state.dt;
        return { state: b.state, changed: b.state !== before, sees: sees, spot: b.spot,
                 reached: b.state === "chase" && kit.distance(n, o.target) <= o.reach };
    };
})();
)JS"
