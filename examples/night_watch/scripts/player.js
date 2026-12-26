// The visitor: walks, looks, uses, and is followed by the camera.
function init() { kit.arrive(self); }

function frame() {
    kit.walk(self, { speed: 3.5, jump: 0 });
    kit.use(self);
    kit.follow(scene.find("Camera"), self, { distance: 6, height: 9, smooth: 0 });
    // What the playtest bot (and a player looking for help) is after here.
    var goal = scene.find("Stairs");
    game.objective(+goal > 0 ? goal : scene.find("WayOut"));
}
