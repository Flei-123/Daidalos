// A stiff generator: one turn only wakes it, the second one keeps it running.
let turns = 2;
let item = "generator running";
let needs = "";          // "a+b": what the engine lacks before it can be turned
var turned = 0, hum = 0;

function init() { if (kit.keep(self)) turned = turns; }

function frame() {
    if (turned < turns) {
        if (kit.usable(self, { text: turned ? "@use.crankAgain" : "@use.crank", hold: 0.8,
                               needs: needs ? needs.split("+") : null, locked: "@locked.generator" }) !== "used") return;
        kit.sound(self, { play: "gate", radius: 14, caption: turned ? "@sound.generatorRuns" : "@sound.generatorCoughs" });
        if (++turned < turns) return;
        kit.keep(self, true);
        kit.give(item);
        kit.flag("generator", true);
        kit.forget(self);
    }
    if ((hum -= state.dt) > 0) return;
    hum = 3;
    kit.sound(self, { play: "generator", radius: 30, kind: "engine" });
}
