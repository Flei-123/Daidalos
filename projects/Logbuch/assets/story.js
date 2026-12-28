// "Das luegende Logbuch" - slice 1: narrator textbox, one lie, one truth.
// WASD move, Shift sprint, Space jump, E read / examine.

var LOG_LINES = [
    "Kapitaens-Log, Tag 1: Anker vor Salzbrand.",
    "Der Adlerstein zeigt den Weg zum Schatz - genau nach Westen.",
    "Salomon? War nie auf See. Ein Landtrottel.",
    "Segel am Horizont. Nichts, was uns betrifft."
];

var TRUTH_TEXT =
    "Das Moos wachst im Westen.\n" +
    "Der Pfeil am Stein zeigt nach OSTEN.\n" +
    "Das Log hat gelogen. Aber warum?";

var AFTER_LIE =
    "... Tja.\n" +
    "Wer auf Karten achtet statt auf Worte,\n" +
    "findet die Wahrheit zwischen den Zeilen.";

var player = -1;
var cam = -1;
var stone = -1;

var nextLine = 0;
var currentLine = LOG_LINES[0];
var mode = "log";
var liesFound = 0;
var truthTimer = 0;
var afterTimer = 0;
var ePrev = false;

var SPEED = 6.0;
var SPRINT_MUL = 1.7;
var JUMP_FORCE = 5.5;
var STONE_RANGE = 3.2;

function init() {
    player = scene.find("Player");
    cam = scene.find("Main Camera");
    stone = scene.find("Adlerstein");
}

function distToStone() {
    if (player < 0 || stone < 0) return 999;
    var a = node.getPos(player);
    var b = node.getPos(stone);
    var dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return Math.sqrt(dx * dx + dy * dy + dz * dz);
}

function movePlayer(dt) {
    if (player < 0) return;
    var vx = 0, vz = 0;
    if (input.key("w") || input.key("up")) vz -= 1;
    if (input.key("s") || input.key("down")) vz += 1;
    if (input.key("a") || input.key("left")) vx -= 1;
    if (input.key("d") || input.key("right")) vx += 1;
    var len = Math.sqrt(vx * vx + vz * vz);
    if (len > 0) {
        var sp = SPEED * (input.key("shift") ? SPRINT_MUL : 1);
        vx = vx / len * sp;
        vz = vz / len * sp;
    }
    var v = body.getVel(player);
    body.setVel(player, vx, v[1], vz);
    if (input.key("space") && body.grounded(player)) {
        body.impulse(player, 0, JUMP_FORCE, 0);
    }
}

function followCam() {
    if (player < 0 || cam < 0) return;
    var p = node.getPos(player);
    node.setPos(cam, p[0], p[1] + 6, p[2] + 10);
    node.setRot(cam, -0.26, 0, 0, 0.966);
}

function handlePress() {
    var e = input.key("e");
    var pressed = e && !ePrev;
    ePrev = e;
    if (!pressed) return;

    if (truthTimer > 0 || afterTimer > 0) {
        truthTimer = 0;
        afterTimer = 0;
        return;
    }
    if (mode === "log") {
        if (nextLine < LOG_LINES.length) {
            nextLine += 1;
            if (nextLine < LOG_LINES.length) {
                currentLine = LOG_LINES[nextLine];
            } else {
                mode = "roam";
                currentLine = "";
            }
        }
        return;
    }
    if (mode === "roam" && distToStone() < STONE_RANGE && liesFound === 0) {
        mode = "truth";
        truthTimer = 8;
        liesFound = 1;
    }
}

var ops = [];       // what paintUI draws this frame, shown as one UI element

function drawUI() {
    ops = [];
    paintUI();
    ui.show(ui.draw({ id: "story", width: "100%", height: "100%", ops: ops }));
}

function paintUI() {
    var sz = ui.viewport();
    var w = sz[0], h = sz[1];

    if (truthTimer > 0) {
        ops.push(["rect", w * 0.15, h * 0.18, w * 0.7, h * 0.3, 0xC0101828]);
        ops.push(["text", w * 0.2, h * 0.22, "ADLERSTEIN - UNTERSUCHT", 30, 0xFFFFD27F]);
        ops.push(["text", w * 0.2, h * 0.30, String(TRUTH_TEXT), 24, 0xFFF0E6C8]);
        ops.push(["text", w * 0.2, h * 0.42, "[E] weiter", 18, 0xFF8899AA]);
        return;
    }

    if (afterTimer > 0) {
        ops.push(["rect", 0, h - 190, w, 190, 0xC0141420]);
        ops.push(["text", 30, h - 170, "DAS LOG", 20, 0xFFFFD27F]);
        ops.push(["text", 30, h - 135, String(AFTER_LIE), 24, 0xFFF0E6C8]);
        return;
    }

    ops.push(["rect", 0, h - 150, w, 150, 0xB0141420]);
    if (mode === "log" && currentLine.length) {
        ops.push(["text", 30, h - 130, "DAS LOG", 20, 0xFFFFD27F]);
        ops.push(["text", 30, h - 95, String(currentLine), 26, 0xFFF0E6C8]);
        ops.push(["text", 30, h - 45, "[E] weiterlesen", 18, 0xFF8899AA]);
    } else if (mode === "roam" || mode === "truth") {
        if (distToStone() < STONE_RANGE && liesFound === 0) {
            ops.push(["text", 30, h - 95, "[E] Adlerstein untersuchen", 24, 0xFFFFD27F]);
        } else if (liesFound > 0) {
            ops.push(["text", 30, h - 95, "Der Adlerstein schweigt.", 22, 0xFF99AABB]);
        } else {
            ops.push(["text", 30, h - 95, "Salzbrand. Der Hafen schlaeft.", 22, 0xFFCCD6E0]);
        }
    }

    ops.push(["text", 30, 30, "Entlarvte Luegen: " + liesFound + "/1", 22, 0xFFFFFFFF]);
    if (liesFound > 0) {
        ops.push(["text", 30, 60, "Das Log wird dich nicht mehr so leicht anluegen.", 18, 0xFF99CCAA]);
    }
}

function frame() {
    var dt = state.dt || 1 / 60;

    if (truthTimer > 0) truthTimer -= dt;
    if (afterTimer > 0) afterTimer -= dt;
    if (mode === "truth" && truthTimer <= 0) {
        mode = "after";
        afterTimer = 8;
    }
    if (mode === "after" && afterTimer <= 0) {
        mode = "roam";
        currentLine = "";
    }

    handlePress();
    movePlayer(dt);
    followCam();
    drawUI();
}
