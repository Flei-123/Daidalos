// The visitor. Everything it can do is in the kit; what it is after says chapter.js.
var MENU = { title: "Whistle Peak", slot: "progress", start: "scenes/park.daidalos",
             languages: [["de", "Deutsch"], ["en", "English"]], defaults: { language: "de" } };

function init() { kit.arrive(self); }

function paused() { kit.gameMenu(MENU); }

function frame() {
    if (kit.gameMenu(MENU)) return;
    var eyes = scene.find("Eyes");
    kit.firstPerson(self, { camera: eyes, steps: "step" });
    kit.use(self, { from: eyes });
    kit.whistle(self, { item: "whistle", shortSound: "whistle_short", longSound: "whistle_long" });
    kit.captions(self);
}
