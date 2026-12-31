// What the car feels, drawn on the screen. `gauges.draw` takes one table of numbers from car.js.
var gauges = (function () {
    var INK = "#ffffffe6", DIM = "#a9adbd", BACK = "#0a0f18c0", GOOD = "#4fd37f", LOUD = "#ff5a3c", WARM = "#ffb347";
    var CIRCLE = 96, G_FULL = 1.5, SLIP_FULL = 6, LOAD_FULL = 7000, RPM_FULL = 7000;
    var trail = [];

    function mix(share) { return share < 0.05 ? GOOD : share < 0.4 ? WARM : LOUD; }

    // Forces as a dot: up is braking, the way one is pushed.
    function gCircle(d) {
        var c = CIRCLE + 24, spot = function (g) { return [c + g[0] / G_FULL * CIRCLE, c + g[1] / G_FULL * CIRCLE]; };
        var ops = [["rect", 0, 0, 2 * c, 2 * c + 34, BACK, 18], ["circle", c, c, CIRCLE, "#ffffff28"],
                   ["circle", c, c, CIRCLE * d.limit / G_FULL, "#4fd37f30"], ["line", c - CIRCLE, c, c + CIRCLE, c, 1.5, "#ffffff60"],
                   ["line", c, c - CIRCLE, c, c + CIRCLE, 1.5, "#ffffff60"]];
        trail.push(spot(d.g));
        if (trail.length > 40) trail.shift();
        trail.forEach(function (p, i) { ops.push(["circle", p[0], p[1], 2 + 2 * i / trail.length, "#ffb34750"]); });
        var now = trail[trail.length - 1];
        ops.push(["circle", now[0], now[1], 9, d.sliding ? LOUD : GOOD]);
        ops.push(["text", c, 2 * c - 6, Math.sqrt(d.g[0] * d.g[0] + d.g[1] * d.g[1]).toFixed(2) + " g", 26, INK, "center"]);
        return ui.draw({ width: 2 * c, height: 2 * c + 34, ops: ops });
    }

    // Four wheels seen from above: height is load, colour is slip.
    function wheel(ops, w, x, y, h) {
        var load = kit.clamp(w.load / LOAD_FULL, 0, 1);
        ops.push(["rect", x, y, 34, h, "#ffffff38", 8]);
        ops.push(["rect", x, y + h * (1 - load), 34, h * load, w.contact ? mix(w.slide / SLIP_FULL) : DIM, 8]);
    }
    function wheelPlan(d) {
        var W = 250, H = 274, ops = [["rect", 0, 0, W, H, BACK, 18]];
        d.wheels.forEach(function (w, i) {
            var right = i % 2, x = right ? W - 74 : 40, y = i < 2 ? 22 : 134;
            wheel(ops, w, x, y, 84);
            ops.push(["text", right ? x - 8 : x + 42, y + 30, w.contact ? w.slide.toFixed(1) : "–", 20, INK, right ? "right" : "left"]);
        });
        ops.push(["text", W / 2, H - 42, d.ground, 24, INK, "center"]);
        return ui.draw({ width: W, height: H, ops: ops });
    }

    function speedometer(d) {
        var W = 420, H = 150, share = kit.clamp(d.rpm / RPM_FULL, 0, 1), ops = [["rect", 0, 0, W, H, BACK, 18]];
        ops.push(["text", 190, 14, String(Math.round(Math.abs(d.speed) * 3.6)), 84, INK, "right"]);
        ops.push(["text", 204, 62, "km/h", 26, DIM, "left"]);
        ops.push(["text", 384, 22, d.gear < 0 ? "R" : String(d.gear), 72, WARM, "right"]);
        ops.push(["rect", 24, 120, W - 48, 12, "#ffffff18", 6]);
        ops.push(["rect", 24, 120, (W - 48) * share, 12, share > 0.85 ? LOUD : GOOD, 6]);
        return ui.draw({ width: W, height: H, ops: ops });
    }

    function tuning(d) {
        return ui.column({ id: "tuning", anchor: "top-left", x: 28, y: 28, gap: 6, padding: 20, background: BACK, borderRadius: 18 },
            d.tuning.map(function (row) {
                return ui.row({ gap: 14 }, [ui.text({ text: row[0], width: 44, color: WARM }), ui.text({ text: row[1], width: 210, color: DIM }),
                                            ui.text({ text: row[2] })]);
            }).concat([ui.text({ text: "@help.drive", class: "muted" }), ui.text({ text: "@help.move", class: "muted" })]));
    }

    function draw(d) {
        if (d.help) ui.show(tuning(d));
        ui.show(ui.row({ id: "dash", anchor: "bottom", y: -24, gap: 16, alignItems: "flex-end" }, [gCircle(d), speedometer(d), wheelPlan(d)]));
        if (d.note) ui.show(ui.box({ id: "note", anchor: "top", y: 40, class: "plate" }, [ui.text({ text: d.note[0], args: d.note[1], class: "h2" })]));
    }
    return { draw: draw };
})();
