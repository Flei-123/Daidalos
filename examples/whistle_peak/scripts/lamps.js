// A string of bulbs. Wakes when somebody whistles near, when `flag` is set, or a moment
// after the string named `after`: that is how the light runs down a street.
let flag = "";
let after = "";
var WITHIN = 16, DELAY = 0.7;
var awake = false, waited = 0;

function init() {
    switchLamps(0);
    if (kit.keep(self)) wake();
}

function isLamp(child) { return node.getNum(+child, "light.range") > 0; }
function switchLamps(on) {
    scene.children(self).filter(isLamp).forEach(function (lamp) { node.setNum(+lamp, "light.enabled", on); });
}

function wake() {
    awake = kit.keep(self, true);
    kit.share("run-lit-" + node.getStr(self, "node.name"), true);
    scene.children(self).forEach(function (child) {
        if (!isLamp(child)) node.setStr(+child, "material", "bulb.daimat");
    });
    switchLamps(1);
}

function frame() {
    if (awake) return;
    var tune = kit.shared("scene-tune", null), p = node.getPos(self);
    var heard = tune && Math.hypot(tune.at[0] - p[0], tune.at[2] - p[2]) < WITHIN;
    if (after && kit.shared("run-lit-" + after, false)) waited += state.dt;
    if (heard || waited > DELAY || (flag && kit.flag(flag))) wake();
}
