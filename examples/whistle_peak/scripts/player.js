// The visitor. Everything it can do is in the kit; what it is after says chapter.js.
function init() { kit.arrive(self); }

function frame() {
    var eyes = scene.find("Eyes");
    kit.firstPerson(self, { camera: eyes, steps: "step" });
    kit.use(self, { from: eyes });
    kit.whistle(self, { item: "whistle", shortSound: "whistle_short", longSound: "whistle_long" });
    kit.captions(self);
}
