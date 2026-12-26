function frame() {
    if (kit.distance(self, scene.find("Player")) < 0.8)
        game.changeScene("scenes/cellar.daidalos", { spawn: "Entry" });
}
