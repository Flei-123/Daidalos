// Two seconds of quiet, then the foot of the tower is blown out.
let clock = 0.0;
let stage = 0;
const HIT = [15.0, 2.0, 0.0];

function frame() {
    clock += state.dt;
    if (stage === 0) {
        kit.breakable.make(scene.find("Tower"));
        kit.wildfire.field(20, 0, { size: 90, speed: 1.6, burns: 25, wind: [2.5, 0.8], scorch: "scorch.daimat" });
        stage = 1;
    } else if (stage === 1 && clock > 2) {
        kit.crater(HIT[0] + 3, HIT[2], 8, 3.5);
        kit.breakable.hit(HIT[0], HIT[1], HIT[2], 13, 7);
        game.burst("explosion", HIT[0], HIT[1] + 2, HIT[2]);
        game.shake(1.0, 45);
        for (let i = -2; i <= 2; ++i) kit.wildfire.ignite(HIT[0] + 7, HIT[2] + i * 3);
        stage = 2;
    }
}
