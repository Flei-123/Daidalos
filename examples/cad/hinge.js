// An assembly: two leaves of a hinge, a pin and four screws, in one STEP file.
//   build/dai cad.build '{"script":"examples/cad/hinge.js","dir":"/tmp/hinge"}'
var width = 40, sheet = 3, knuckle = 8, pinD = 4;
var opened = 60;    // degrees between the leaves

function leaf(name, from, to) {
    var part = kit.cad.part(name, { material: "brass", color: "#c9a14a" });
    part.extrude({ from: from, to: to, rotate: [90, 0, 0], sketch: { shapes: [ kit.cad.circle(0, 0, knuckle) ] } });
    part.extrude({ height: sheet, sketch: { shapes: [ kit.cad.rect(0, -to, 30, to - from) ] }, move: [0, 0, -knuckle / 2] });
    part.hole({ plane: "XZ", offset: to, at: [[0, 0]], d: pinD + 0.1 });
    part.hole({ offset: -knuckle / 2 + sheet, at: [[18, -(from + to) / 2]], d: 4.2, countersink: { d: 7.5 } });
    return part;
}

var pin = kit.cad.part("pin", { material: "steel", color: "#8d97a6" });
pin.extrude({ height: width, rotate: [90, 0, 0], sketch: { shapes: [ kit.cad.circle(0, 0, pinD) ] } });

var hinge = kit.cad.assembly("hinge");
hinge.place(leaf("fixed_leaf", 0, width / 2 - 0.1));
hinge.place(leaf("moving_leaf", width / 2 + 0.1, width), { rotate: [0, -opened, 0] });
hinge.place(pin);
hinge.save(["hinge.step", "hinge.glb"], { overlaps_above: 0.5 });
