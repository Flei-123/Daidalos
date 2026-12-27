// A loose part of the film's crash. It is carried at (cx, cy, cz) for `hold` seconds, as if it
// still had a rail under it, then thrown at (vx, vy, vz) with a twist, and left to the physics.
let hold = 0;
let cx = 0;
let cy = 0;
let cz = 0;
let vx = 0;
let vy = 0;
let vz = 0;
let tx = 0;
let ty = 0;
let tz = 0;
let twist = 0.25;       // seconds the torque acts

var time = 0, thrown = false, twisting = false;

function frame() {
    if (!thrown) {
        if (time < hold) {
            // set anew every tick, or gravity would pull it off the line it rides
            self.velocity = [cx, cy, cz];
        } else {
            self.velocity = [vx, vy, vz];
            self.rigidbody.torque = [tx, ty, tz];
            thrown = twisting = true;
        }
    } else if (twisting && time > hold + twist) {
        // a torque lasts until it is taken back
        self.rigidbody.torque = [0, 0, 0];
        twisting = false;
    }
    time += state.dt;
}
