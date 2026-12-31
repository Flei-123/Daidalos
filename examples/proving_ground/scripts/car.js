// The car on the proving ground: driving, cameras, setting down, tuning and what it measures.
include("gauges.js");
include("measure.js");

var MENU = { title: "@ground.title", start: "scenes/ground.daidalos", languages: [["de", "Deutsch"], ["en", "English"]],
             defaults: { language: "de" } };
var STOPS = ["start", "asphalt", "wet", "gravel", "grass", "sand", "snow", "ice", "table", "gap", "loop", "pipe", "tube", "rollers", "spine", "box", "quarter", "stairs", "bank",
             "slalom", "circle", "washboard", "twist", "logs", "slope", "hills", "crash"];
var MIDDLE = 0.6, FALLEN = -5;          // metres
var STEEP = 0.85;                       // upward part of the car's own up: from here the camera turns over with it
var CAMERAS = ["chase", "hood", "far"];
var OPTIONS = { drive: ["rear", "front", "all"], abs: ["off", "on"], traction: ["off", "on"], grip: [1.3, 1.0, 0.7, 1.8],
                springs: ["normal", "soft", "hard"] };
var KEYS = { drive: "1", abs: "2", traction: "3", grip: "4", springs: "5" };
var SPRINGS = { normal: [1.7, 0.55, 12000], soft: [1.05, 0.3, 3000], hard: [2.6, 0.8, 26000] };       // Hz, damping, N/m
var SLIDE_SHARE = 0.9 / 1.3;            // of the grip a tyre has left once it slides

var chosen = { drive: 0, abs: 0, traction: 0, grip: 0, springs: 0 };
var stop = 0, view = 0, help = true, heading = 0;

function choice(name) { return OPTIONS[name][chosen[name]]; }

var APPLY = {
    drive: function (kind) {
        ["WheelFL", "WheelFR"].forEach(function (n) { scene.find(n).wheel.driven = kind !== "rear"; });
        ["WheelRL", "WheelRR"].forEach(function (n) { scene.find(n).wheel.driven = kind !== "front"; });
    },
    abs: function (on) { self.vehicle.antiLock = on === "on"; },
    traction: function (on) { self.vehicle.traction = on === "on"; },
    grip: function (grip) { self.vehicle.tireGrip = grip; self.vehicle.tireSlide = grip * SLIDE_SHARE; },
    springs: function (kind) {
        self.vehicle.suspensionFrequency = SPRINGS[kind][0];
        self.vehicle.suspensionDamping = SPRINGS[kind][1];
        self.vehicle.antiRoll = SPRINGS[kind][2];
    }
};

function setDown(at, yaw) {
    self.position = [at[0], at[1] + MIDDLE, at[2]];
    kit.turn(self, yaw, 0);
    self.velocity = [0, 0, 0];
    self.spin = [0, 0, 0];
    heading = yaw;
    measure.forget();
}

function goToStop(index) {
    stop = (index + STOPS.length) % STOPS.length;
    var spot = scene.find("Stop_" + STOPS[stop]), ahead = kit.facing(spot);
    setDown(kit.point(spot), Math.atan2(-ahead[0], -ahead[2]));
    measure.say("@stop." + STOPS[stop]);
}

function keys() {
    if (kit.pressed("r") || kit.pressed("pad-x")) setDown(kit.point(self), heading);
    if (kit.pressed("t") || kit.pressed("pad-y")) goToStop(stop + 1);
    if (kit.pressed("g") || kit.pressed("pad-back")) goToStop(stop - 1);
    if (kit.pressed("c") || kit.pressed("pad-rb")) view = (view + 1) % CAMERAS.length;
    if (kit.pressed("h")) help = !help;
    Object.keys(KEYS).forEach(function (name) {
        if (!kit.pressed(KEYS[name])) return;
        chosen[name] = (chosen[name] + 1) % OPTIONS[name].length;
        if (APPLY[name]) APPLY[name](choice(name));
    });
}

function moveCamera(speed, standing) {
    var camera = scene.find("Camera"), ahead = kit.facing(self), upright = measure.up(self)[1];
    if (upright > 0.35) heading = Math.atan2(-ahead[0], -ahead[2]);      // on its roof or its tail a car has none
    camera.camera.fov = 60 + 14 * kit.clamp(speed / 45, 0, 1);
    if (CAMERAS[view] === "hood") {
        var at = measure.toWorld(self, [0, 0.72, -0.35]), turn = node.getRot(self);
        camera.position = at;
        node.setRot(camera, turn[0], turn[1], turn[2], turn[3]);
        return;
    }
    var far = CAMERAS[view] === "far";
    kit.follow(camera, self, { yaw: heading, distance: far ? 15 : 6, height: far ? 7 : 2.1, smooth: far ? 0.3 : 0.09, aim: 0.6,
                               lean: !far && standing && upright < STEEP, turn: standing ? 0.15 : 0.5, clear: 0.35 });
}

function tuningRows() {
    return Object.keys(KEYS).map(function (name) {
        var value = choice(name);
        return [KEYS[name], "@tune." + name, typeof value === "number" ? value.toFixed(1) : "@tune." + name + "." + value];
    });
}

function paused() { kit.gameMenu(MENU); }

function frame() {
    if (kit.gameMenu(MENU)) return;
    keys();
    var drive = kit.drive(self, { marks: "signs/tire.daimat", engine: "engine", skid: "skid" });
    if (kit.point(self)[1] < FALLEN) goToStop(stop);
    moveCamera(Math.abs(drive.speed), drive.wheels.every(function (w) { return w.contact; }));
    var seen = measure.tick(self, drive, choice("grip"));
    gauges.draw({ speed: drive.speed, rpm: self.vehicle.rpm, gear: self.vehicle.gear, wheels: seen.wheels, ground: "@surface." + seen.surface,
                  g: seen.g, limit: choice("grip") * seen.grip, sliding: seen.sliding, note: seen.note, tuning: tuningRows(), help: help });
}
