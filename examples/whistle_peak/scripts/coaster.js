// The ride: along the marks Track0, Track1 and so on, up on the chain and down by weight.
let to = "station";
let spawn = "TunnelMouth";
var stops = [];

function init() {
    for (var i = 0, mark; +(mark = scene.find("Track" + i)) > 0; i++) stops.push(node.getPos(mark));
}

function frame() {
    var now = kit.ride(self, { stops: stops, speed: 7, fall: 0.75, seat: [0, 0.55, 0.3], needs: "coaster power",
                               text: "@use.ride", locked: "@locked.ride" });
    if (now === "done") game.changeScene("scenes/" + to + ".daidalos", { spawn: spawn });
}
