// What walks here. Stands until the flag or item `wakes` is there, then goes along the marks
// Route0, Route1 and so on. `hums`: the whistle in the visitor's pocket answers to it, so
// it always finds the way. Once the flag `waits` is set it hunts no more: it goes to the mark
// Threshold and stands there until the visitor has decided who gets the whistle.
let wakes = "";
let speed = 0.9;
let chase = 3.3;
let sight = 10;
let hums = false;
let waits = "";
var CLIP_SPEED = { walk: 0.4, stride: 1.5, chase: 3.2 };    // m/s the clips are made for
var STRIDES_FROM = 0.8;                                     // m/s
var SPEAKS_EVERY = 11, HUMS_EVERY = 1.5, LINES = 4;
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

function move(state) {
    if (state === "search") return kit.clip(model, "listen");
    var pace = state === "chase" ? chase : speed;
    var clip = state === "chase" ? "chase" : pace > STRIDES_FROM ? "stride" : "walk";
    kit.clip(model, clip, { speed: pace / CLIP_SPEED[clip] });
}

function face(target) {
    var p = node.getPos(self), t = node.getPos(target);
    kit.turn(self, Math.atan2(p[0] - t[0], p[2] - t[2]), 0);
}

function wait() {
    if (kit.goTo(self, scene.find("Threshold"), { speed: speed, reach: 0.4 }) === "going") return move("patrol");
    kit.halt(self);
    face(scene.find("Player"));
    kit.clip(model, "listen");
    if (kit.usable(self, { text: "@use.giveBack", needs: "whistle" }) !== "used") return;
    kit.take("whistle");
    kit.forget(self);
    kit.flag("whistle returned", true);
    kit.flag("whistle given", true);
}

function rest() {
    kit.halt(self);
    if (kit.flag("whistle returned")) kit.clip(model, "dance");
    else kit.clip(model, "collapse", { once: true });
    kit.share("scene-parade", "off");
}

function frame() {
    if (kit.flag("whistle given")) return rest();
    if (!awake()) return kit.clip(model, "stand");
    if (waits && kit.flag(waits)) {
        kit.share("scene-parade", "wait");
        return wait();
    }
    follow();
    var e = kit.enemy(self, { target: scene.find("Player"), route: route, speed: speed, chaseSpeed: chase, sight: sight,
                              fov: 90, eyes: 0.8, hearing: 1.1, reach: 1.3, lookTime: 3, searchTime: 7 });
    kit.share("scene-parade", e.state);
    move(e.state);
    if (e.changed && e.state === "chase") speak("@voice.found");
    else if ((silence -= state.dt) <= 0) speak("@voice." + said++ % LINES);
    if (!e.reached) return;
    fx.flash(0, 0, 0, 1);
    kit.caption("@caught");
    kit.share("run-caught", true);
    kit.retry();
}
