/* kit.gangway: planks or steps that give under whoever walks on them and keep
 * swinging. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var gangways = {};
    var NEIGHBOUR = 0.45;       // how much of a plank's load the next one takes
    var STRIDE = 0.35;          // seconds between the kicks of walking feet
    var SWING_RATE = 5.5;       // rad/s of the sideways swing

    function start(planks) {
        return { swing: 0, phase: 0, stride: 0,
                 planks: planks.map(function (p) {
                     return { rest: node.getPos(+p), drop: 0, speed: 0 };
                 }) };
    }

    // Each plank is a damped spring; walking feet kick it.
    function give(way, loads, o) {
        var kick = false;
        if ((way.stride -= state.dt) <= 0 && loads.some(function (l) { return l.speed > 0.5; })) {
            kick = true;
            way.stride = STRIDE;
            way.swing = Math.min(o.sway, way.swing + o.sway * 0.25);
        }
        way.planks.forEach(function (plank, i) {
            var weight = loads[i].count + NEIGHBOUR * ((loads[i - 1] || { count: 0 }).count +
                                                       (loads[i + 1] || { count: 0 }).count);
            var force = o.stiffness * (weight * o.sag - plank.drop) - o.damping * plank.speed;
            plank.speed += force * state.dt + (kick && loads[i].count ? o.sag * 6 : 0);
            plank.drop += plank.speed * state.dt;
        });
    }

    // Call in moveFloors(). planks: the nodes from one end to the other. sag in metres
    // per person, sway in metres sideways, axis: the direction it swings. Answers the
    // largest drop.
    kit.gangway = function (n, planks, opts) {
        var o = kit.options(opts, { sag: 0.05, stiffness: 90, damping: 4, sway: 0.05, calm: 0.6,
                                    axis: [1, 0, 0] });
        var way = gangways[+n] || (gangways[+n] = start(planks));
        var loads = planks.map(function (p) { return physics.load(p); });
        give(way, loads, o);
        way.swing *= Math.max(0, 1 - o.calm * state.dt);
        way.phase += SWING_RATE * state.dt;
        var deepest = 0, last = planks.length - 1;
        way.planks.forEach(function (plank, i) {
            // the ends are fixed, the middle swings most
            var side = way.swing * Math.sin(way.phase) * Math.sin(Math.PI * (i + 0.5) / (last + 1));
            node.setPos(+planks[i], plank.rest[0] + o.axis[0] * side, plank.rest[1] - plank.drop,
                        plank.rest[2] + o.axis[2] * side);
            deepest = Math.max(deepest, plank.drop);
        });
        return deepest;
    };
})();
)JS"
