/* kit.director: measures how tense the player is and picks quiet, a hint or an attack
 * (docs/FIGURES.md). Deterministic: its own seeded dice, state rewinds with the script.
 * Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var directors = {};

    // mulberry32: small, and the same on every machine.
    function random(d) {
        d.seed = (d.seed + 0x6D2B79F5) | 0;
        var t = Math.imul(d.seed ^ (d.seed >>> 15), 1 | d.seed);
        t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    }

    // Weighted pick that never repeats the scare before it.
    function pick(d, list) {
        var open = list.filter(function (s) { return s.name !== d.last; });
        var total = open.reduce(function (sum, s) { return sum + (s.weight === undefined ? 1 : s.weight); }, 0);
        var at = random(d) * total;
        for (var i = 0; i < open.length; i++) {
            at -= open[i].weight === undefined ? 1 : open[i].weight;
            if (at < 0) return open[i];
        }
        return null;
    }

    function measure(d, o) {
        var near = 0;
        if (o.player) {
            var p = node.getPos(+o.player);
            o.threats.forEach(function (threat) {
                var t = node.getPos(+threat);
                near = Math.max(near, 1 - Math.hypot(t[0] - p[0], t[1] - p[1], t[2] - p[2]) / o.near);
            });
        }
        d.tension += (near > 0 ? near * o.rise : -o.decay) * state.dt + o.stress;
        d.tension = kit.clamp(d.tension, 0, 1);
    }

    function enter(d, mood) { d.mood = mood; d.time = 0; d.gap = 0; }

    function scare(d, o, list) {
        var s = pick(d, list);
        if (!s) return "";
        d.last = s.name;
        d.tension = kit.clamp(d.tension + (s.tension === undefined ? 0.2 : s.tension), 0, 1);
        d.gap = o.gap[0] + random(d) * (o.gap[1] - o.gap[0]);
        return s.name;
    }

    var MOODS = {
        calm: function (d, o) {
            if (d.time >= o.calmTime && d.tension <= o.low) { enter(d, "hint"); d.hints = 0; }
            return "";
        },
        hint: function (d, o) {
            if (d.tension >= o.high) { enter(d, "calm"); return ""; }
            if (d.gap > 0) return "";
            if (d.hints >= o.hintsBeforeAttack && o.attacks.length) {
                enter(d, "attack");
                return scare(d, o, o.attacks);
            }
            d.hints++;
            return scare(d, o, o.hints);
        },
        attack: function (d, o) {
            if (d.time >= o.attackTime || d.tension >= 1) enter(d, "calm");
            return "";
        }
    };

    // Call every frame. options: player, threats [nodes], near (m), rise, decay (per s), stress (added
    // now), hints and attacks [{name, weight, tension}], hintsBeforeAttack, gap [min, max] s,
    // calmTime, attackTime, low, high, seed, hold (true: nothing starts). scare: the one to play now.
    kit.director = function (options) {
        var o = kit.options(options, { id: "director", player: 0, threats: [], near: 10, rise: 0.25,
                                       decay: 0.06, stress: 0, hints: [], attacks: [], hintsBeforeAttack: 2,
                                       gap: [8, 20], calmTime: 30, attackTime: 20, low: 0.35, high: 0.85,
                                       seed: 1, hold: false });
        var d = directors[o.id] || (directors[o.id] = { seed: o.seed | 0, mood: "calm", time: 0, gap: 0,
                                                        hints: 0, tension: 0, last: "" });
        d.time += state.dt;
        d.gap -= state.dt;
        measure(d, o);
        var chosen = o.hold ? "" : MOODS[d.mood](d, o);
        kit.share("scene-" + o.id, { mood: d.mood, tension: d.tension, last: d.last });
        return { mood: d.mood, tension: d.tension, scare: chosen };
    };
})();
)JS"
