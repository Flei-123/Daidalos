// Turns once the organ has been answered; the prints on the platform show then.
var angle = 0, speed = 0;
var FULL = 0.5;         // rad/s

function init() { if (kit.flag("theatre")) speed = FULL; }

function frame() {
    if (!kit.flag("theatre")) return;
    if (speed === 0) kit.sound(self, { play: "gate", radius: 30, caption: "@sound.carousel", seconds: 5 });
    speed = Math.min(FULL, speed + 0.1 * state.dt);
    angle += speed * state.dt;
    kit.turn(self, angle, 0);
}
