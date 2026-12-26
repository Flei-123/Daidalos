function frame() {
    if (kit.distance(self, scene.find("Player")) < 0.8) game.win("out of the park");
}
