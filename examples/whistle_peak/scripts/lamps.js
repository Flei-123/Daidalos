// A garland and what shines with it: bulbs, windows, lamps. Wakes when somebody whistles
// near, when `flag` is set, or a moment after the group named `after`: that is how the
// light runs down a street. Old wires: a group stutters when it wakes and now and then later.
let flag = "";
let after = "";
let always = false;      // burns from the start and is left alone: a film keys its lamps itself
var WITHIN = 16, DELAY = 0.7;
var START = [0.12, 0.2, 0.26, 0.55, 0.62];      // seconds at which a waking group changes its mind
var STUTTER_EVERY = 23, STUTTER = 0.09;         // seconds
var awake = false, waited = 0, burning = 0, lit = null;

function init() {
    if (always) return;
    light(false);
    awake = kit.keep(self);
    if (awake) { burning = STUTTER_EVERY; light(true); }
}

function light(on) {
    if (on === lit) return;
    lit = on;
    scene.children(self).forEach(function (child) {
        if (node.getNum(+child, "lights.enabled")) node.setNum(+child, "lights.lit", on ? 1 : 0);
        else if (node.getNum(+child, "light.range") > 0) node.setNum(+child, "light.enabled", on ? 1 : 0);
        else node.setStr(+child, "material", on ? "bulb.daimat" : "bulb_off.daimat");
    });
}

function burn() {
    burning += state.dt;
    var changes = START.filter(function (at) { return burning > at; }).length;
    var later = (burning + (+self * 7) % STUTTER_EVERY) % STUTTER_EVERY;
    light(changes < START.length ? changes % 2 === 0 : later > STUTTER);
}

function wake() {
    awake = kit.keep(self, true);
    kit.share("run-lit-" + node.getStr(self, "node.name"), true);
}

function frame() {
    if (always) return;
    if (awake) { burn(); return; }
    var tune = kit.shared("scene-tune", null), p = node.getPos(self);
    var heard = tune && Math.hypot(tune.at[0] - p[0], tune.at[2] - p[2]) < WITHIN;
    if (after && kit.shared("run-lit-" + after, false)) waited += state.dt;
    if (heard || waited > DELAY || (flag && kit.flag(flag))) wake();
}
