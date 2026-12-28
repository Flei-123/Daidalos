// A tall shape that is there for a moment. The node is built where it shows and waits out of
// sight until the visitor comes within `radius` of the mark `from`; it is gone again after
// `stays` seconds, or as soon as they walk up to it. Only ever once.
let from = "";
let after = "";             // a flag or "+item" needed first
let radius = 4;
let flees = 8;
let stays = 2.5;
let sound = "gate";
var AWAY = 60;              // metres below its place
var home, left = 0;

function init() {
    home = node.getPos(self);
    show(false);
}

function show(on) { node.setPos(self, [home[0], on ? home[1] : home[1] - AWAY, home[2]]); }

function ready() { return !after || (after[0] === "+" ? kit.has(after.slice(1)) : kit.flag(after)); }

// Measured over the ground: the figure waits far below.
function visitorFrom(spot) {
    var p = node.getPos(scene.find("Player"));
    return Math.hypot(p[0] - spot[0], p[2] - spot[2]);
}

function appear() {
    var p = node.getPos(scene.find("Player"));
    left = stays;
    show(true);
    kit.turn(self, Math.atan2(p[0] - home[0], p[2] - home[2]), 0);
    audio.play3d(sound, home[0], home[1], home[2]);
}

function frame() {
    if (left > 0) {
        left -= state.dt;
        kit.clip(self, "stand");
        if (left <= 0 || visitorFrom(home) < flees) { left = 0; show(false); }
    } else if (!kit.keep(self) && ready() && visitorFrom(node.getPos(scene.find(from))) < radius) {
        kit.keep(self, true);
        appear();
    }
}
