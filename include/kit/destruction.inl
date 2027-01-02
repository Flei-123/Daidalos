/* kit.breakable: structures that break and fall while the game runs
 * (docs/DESTRUCTION.md). Native, src/game/destruction/. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    // The children of `node` are the pieces (boxes with rigidbody.enabled 0).
    // reserve: times its intact load a piece carries; span: pieces it may hang sideways.
    // dust: an emitter node whose burst is copied to every place that breaks.
    kit.breakable = {
        make: function (node, opts) {
            var o = opts || {};
            return __game("break.make", "", node.__n, o.reserve || 0, o.span || 0, o.dust ? o.dust.__n : 0);
        },
        hit: function (x, y, z, radius, speed) {
            return __game("break.hit", "", x, y, z, radius, speed === undefined ? 8 : speed);
        },
        stats: function () {
            var s = __game_list("break.stats", "") || [0, 0, 0, 0, 0, 0, 0, 0];
            return { standing: s[0], fallen: s[1], crumbled: s[2], waiting: s[3], bodies: s[4], highest: s[5], rubble: s[6], dust: s[7] };
        }
    };
    // Fire running over the ground. scorch: material of the marks it leaves.
    kit.wildfire = {
        field: function (x, z, opts) {
            var o = opts || {}, wind = o.wind || [0, 0];
            return __game("fire.make", o.scorch || "", x, z, o.size || 90, o.speed || 0, o.burns || 0, wind[0], wind[1]);
        },
        ignite: function (x, z) { return __game("fire.ignite", "", x, z) === 1; },
        stats: function () {
            var s = __game_list("fire.stats", "") || [0, 0];
            return { burning: s[0], burnt: s[1] };
        }
    };
    // soil: decal material of the thrown earth, laid over hole and rim.
    kit.crater = function (x, z, radius, depth, soil) {
        return __game("land.crater", soil || "", x, z, radius, depth === undefined ? radius / 3 : depth) === 1;
    };
})();
)JS"
