// The visitor. Everything it can do is in the kit; what it is after says chapter.js.
var MENU = { title: "@game.title", slot: "progress", start: "scenes/park.daidalos",
             languages: [["de", "Deutsch"], ["en", "English"]], defaults: { language: "de" } };

// Indoors the torch is already on: nobody should have to find the key in the dark.
var DARK = { "scenes/theatre.daidalos": true, "scenes/station.daidalos": true };
var HINT = "torch-hint";

function init() { kit.arrive(self); }

function paused() { kit.gameMenu(MENU); }

function frame() {
    if (kit.gameMenu(MENU)) return;
    var eyes = scene.find("Eyes");
    kit.firstPerson(self, { camera: eyes, steps: "step" });
    kit.use(self, { from: eyes });
    kit.whistle(self, { item: "whistle", shortSound: "whistle_short", longSound: "whistle_long" });
    kit.flashlight(scene.find("Torch"), { key: "f", seconds: 1e9, intensity: 5, on: !!DARK[game.scene()] });
    if (DARK[game.scene()] && !kit.shared(HINT, false)) {
        kit.share(HINT, true);
        kit.note("@hint.torch", { seconds: 6 });
    }
    kit.captions(self);
}
