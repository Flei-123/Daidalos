// Drifts in front of the arm so that reaching has to follow.
let clock = 0.0;

function frame() {
    clock += state.dt;
    self.position = [-1.1 + 0.35 * Math.sin(1.3 * clock), 1.35 + 0.35 * Math.sin(0.9 * clock), 0.7 + 0.3 * Math.cos(1.1 * clock)];
}
