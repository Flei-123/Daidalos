// The way into another scene.
let to = "";
let spawn = "";
let radius = 1.2;

function frame() {
    if (kit.distance(self, scene.find("Player")) < radius) game.changeScene("scenes/" + to + ".daidalos", { spawn: spawn });
}
