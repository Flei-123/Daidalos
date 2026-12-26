// Sets a flag when the visitor comes by.
let flag = "";
let radius = 2;

function frame() {
    if (!kit.flag(flag) && kit.distance(self, scene.find("Player")) < radius) kit.flag(flag, true);
}
