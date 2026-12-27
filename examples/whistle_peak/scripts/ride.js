// Turns a ride once `flag` is set (at once without a flag): around `axis` (y like a carousel, z like a big wheel).
// Children whose names begin with `hung` are turned back, so that they keep hanging.
let axis = "y";
let flag = "theatre";
let hung = "";
let speed = 0.5;        // rad/s at full speed
let sound = "";         // played once when the ride sets off
let caption = "";
var SPIN_UP = 0.1;      // rad/s per second
var angle = 0, now = 0;

function on() { return !flag || kit.flag(flag); }

function init() { if (on()) now = speed; }

function roll(n, a) { node.setRot(n, 0, 0, Math.sin(a / 2), Math.cos(a / 2)); }

function frame() {
    if (!on()) return;
    if (now === 0 && sound) kit.sound(self, { play: sound, radius: 30, caption: caption, seconds: 5 });
    now = Math.min(speed, now + SPIN_UP * state.dt);
    angle += now * state.dt;
    if (axis !== "z") { kit.turn(self, angle, 0); return; }
    roll(+self, angle);
    if (hung) scene.children(self).forEach(function (child) {
        if (node.getStr(+child, "node.name").indexOf(hung) === 0) roll(+child, -angle);
    });
}
