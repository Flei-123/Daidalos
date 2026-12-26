// Has no handle: opens for good when its flag is set.
let flag = "";
let sx = 0;
let sy = 0;
let sz = 0;
let seconds = 2;
var shut, at = 0;

function init() {
    shut = node.getPos(self);
    if (kit.flag(flag)) at = 1;
    place();
}

function place() { node.setPos(self, shut[0] + sx * at, shut[1] + sy * at, shut[2] + sz * at); }

function frame() {
    if (at >= 1 || !kit.flag(flag)) return;
    if (at === 0) kit.sound(shut, { play: "gate", radius: 10, kind: "door", caption: "@sound.gate" });
    at = Math.min(1, at + state.dt / seconds);
    place();
}
