// What walks here. Stands until the flag or item `wakes` is there, then goes along the marks
// Route0, Route1 and so on. `hums`: the whistle in the visitor's pocket answers to it, so
// it always finds the way.
let wakes = "";
let speed = 0.9;
let chase = 3.3;
let sight = 10;
let hums = false;
var WALK_CLIP = 0.4, CHASE_CLIP = 3.2;          // m/s the clips are made for
var SPEAKS_EVERY = 11, HUMS_EVERY = 1.5, LINES = 4;
var CLIPS = { patrol: "walk", investigate: "walk", giveup: "walk", search: "listen", chase: "chase" };
var route = [], silence = 2, said = 0, hum = 0, model;

function init() {
    model = scene.find("ParadeModel");
    for (var i = 0, mark; +(mark = scene.find("Route" + i)) > 0; i++) route.push(node.getPos(mark));
}

function awake() { return wakes[0] === "+" ? kit.has(wakes.slice(1)) : kit.flag(wakes); }

function speak(words) {
    silence = SPEAKS_EVERY;
    kit.sound(self, { play: "voice", caption: words, seconds: 4 });
}

function follow() {
    if (!hums || kit.heldBy() || (hum -= state.dt) > 0) return;
    hum = HUMS_EVERY;
    kit.noise(scene.find("Player"), 45, "hum");
}

function frame() {
    if (kit.flag("whistle given")) {
        kit.halt(self);
        kit.clip(model, "collapse", { once: true });
        return kit.share("scene-parade", false);
    }
    if (!awake()) return kit.clip(model, "stand");
    kit.share("scene-parade", true);
    follow();
    var e = kit.enemy(self, { target: scene.find("Player"), route: route, speed: speed, chaseSpeed: chase, sight: sight,
                              fov: 90, eyes: 0.8, hearing: 1.1, reach: 1.3, lookTime: 3, searchTime: 7 });
    kit.clip(model, CLIPS[e.state], { speed: e.state === "chase" ? chase / CHASE_CLIP : e.state === "search" ? 1 : speed / WALK_CLIP });
    if (e.changed && e.state === "chase") speak("@voice.found");
    else if ((silence -= state.dt) <= 0) speak("@voice." + said++ % LINES);
    if (!e.reached) return;
    fx.flash(0, 0, 0, 1);
    kit.caption("@caught");
    kit.retry();
}
