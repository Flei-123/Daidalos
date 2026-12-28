// Runs the pump: E switches it, and the tank fills for as long as it runs.
let speed = 0.16;
let rise = 0.03;
var on = true;

function frame() {
    if (kit.pressed("e")) on = !on;
    kit.slime(scene.find("Crude"), { on: on, speed: speed, level: 0.95, rise: rise });
    kit.slime(scene.find("Fill"), { on: on, speed: 0.04, level: 1, rise: rise / 2 });
}
