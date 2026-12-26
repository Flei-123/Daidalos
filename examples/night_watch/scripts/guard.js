// Patrols between two posts; sees, hears, chases, searches and gives up.
function frame() {
    var guard = kit.enemy(self, {
        target: scene.find("Player"),
        route: [node.getPos(scene.find("PostNorth")), node.getPos(scene.find("PostSouth"))],
        speed: 1.5, chaseSpeed: 2.6, sight: 8, fov: 90, searchTime: 4
    });
    kit.share("run-guard", guard.state);
    if (guard.reached) game.lose("caught by the guard");
}
