// The show of the middle arm: reach for the orb, wind round the post, let go, draw back.
let clock = 0.0;

function frame() {
    clock += state.dt;
    var options = {};
    if (clock > 2.5 && clock <= 7) options.target = scene.find("Orb");
    else if (clock > 7 && clock <= 13) options.wrap = { at: [1.0, 1.0, 0], radius: 0.15, pitch: 0.2 };
    else if (clock > 16 && clock <= 19) options.retract = true;
    kit.tentacle(self, options);
}
