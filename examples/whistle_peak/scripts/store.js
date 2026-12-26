// The big door of the store: up as soon as the fuse is gone from its bench.
var shut, at = 0;
var HEIGHT = 2.9, SECONDS = 4;

function init() { shut = node.getPos(self); }

function frame() {
    if (at >= 1 || !kit.has("fuse")) return;
    if (at === 0) kit.sound(shut, { play: "gate", radius: 0, caption: "@sound.gate", seconds: 4 });
    at = Math.min(1, at + state.dt / SECONDS);
    node.setPos(self, shut[0], shut[1] + HEIGHT * at, shut[2]);
}
