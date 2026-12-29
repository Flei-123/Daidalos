// A fright that happens once: when `after` (a "+item" or a flag) is there and the visitor comes
// near, something sounds, words say so and the lamp `lamp` dies for a moment.
let after = "";
let radius = 8;
let play = "gate";
let words = "";
let lamp = "";
var DARK_SECONDS = 2.5;
var dark = 0;

function due() { return after[0] === "+" ? kit.has(after.slice(1)) : kit.flag(after); }

function light(on) { if (lamp) node.setNum(scene.find(lamp), "light.enabled", on); }

function frame() {
    if (dark > 0 && (dark -= state.dt) <= 0) light(1);
    if (kit.keep(self) || !due() || kit.distance(self, scene.find("Player")) > radius) return;
    kit.keep(self, true);
    // radius 0: what only frightens must not draw whoever listens
    kit.sound(self, { play: play, radius: 0, caption: words });
    light(0);
    dark = DARK_SECONDS;
}
