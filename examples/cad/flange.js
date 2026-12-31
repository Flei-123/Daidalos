// A flange drawn by script:  build/dai cad.build '{"script":"examples/cad/flange.js","dir":"/tmp/flange"}'
var holes = 6, outer = 60;

var flange = kit.cad.part("flange", { material: "steel", params: { thickness: 6 } });
// The half section, turned around the vertical axis: x is the radius, y the height.
flange.revolve({ sketch: { shapes: [ kit.cad.polygon(
    [[8, 0], [outer / 2, 0], [outer / 2, "thickness"], [15, "thickness"], [15, 20], [8, 20]],
    { corners: [ { at: 3, fillet: 3 }, { at: 2, chamfer: 1 } ] }) ] } });
flange.hole({ offset: "thickness", d: 5, circle: { r: 23, count: holes } });

flange.save(["flange.step", "flange.stl"]);
