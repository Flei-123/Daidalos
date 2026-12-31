// The thread: one goal at a time in words, and the end of the scene for whoever wants to
// find the way alone. `until` is an item ("+fuse") or a flag; `tilly` is what she does and
// writes on the nearest screen when that step begins. The last goal can be reached in two
// places, `decision` is the one the mark shows (and the playtest bot goes to).
let decision = "Microphone";
// Ways are looked for in the park only, not in the kilometres of valley around it.
var PARK = { min: [-27, -2, -88], max: [27, 6, 74] }, LAKE = { min: [-8, -2, -52], max: [114, 6, 16] },
    STATION = { min: [-10, -2, -78], max: [60, 6, 12] };
var SCENES = {
    "scenes/park.daidalos": { end: "TheatreDoorway", ways: PARK, steps: [
        { until: "+booth key", text: "@goal.gate" },
        { until: "+lever handle", text: "@goal.handle" },
        { until: "gate", text: "@goal.lever" },
        { until: "+whistle", text: "@goal.lost", tilly: ["wave", "@tilly.hello"] },
        { until: "+street tune", text: "@goal.street", tilly: ["proud", "@tilly.whistle"] },
        { until: "+street tune end", text: "@goal.streetEnd" },
        { until: "street", text: "@goal.streetPlay" },
        { until: "organ wind", text: "@goal.organWind", tilly: ["curious", "@tilly.throat"] },
        { until: "+organ tune", text: "@goal.organ" },
        { until: "+organ tune end", text: "@goal.organEnd" },
        { until: "theatre", text: "@goal.theatre", tilly: ["still", ""] },
        { until: "", text: "@goal.inside" }] },
    "scenes/theatre.daidalos": { end: "FireExitDoorway", steps: [
        { until: "+drawer key", text: "@goal.drawer", tilly: ["curious", "@tilly.fuse"] },
        { until: "+workshop key", text: "@goal.workshop" },
        { until: "+fuse", text: "@goal.fuse" },
        { until: "+exit released", text: "@goal.weights", tilly: ["still", ""] },
        { until: "", text: "@goal.out" }] },
    "scenes/lake.daidalos": { end: "CoasterCar", ways: LAKE, steps: [
        { until: "+spark plug", text: "@goal.plug", tilly: ["wave", "@tilly.coaster"] },
        { until: "+fuel can", text: "@goal.fuel" },
        { until: "+generator running", text: "@goal.generator" },
        { until: "+track set", text: "@goal.points" },
        { until: "+coaster power", text: "@goal.breaker", tilly: ["proud", "@tilly.power"] },
        { until: "", text: "@goal.ride", tilly: ["happy", "@tilly.ride"] }] },
    "scenes/station.daidalos": { end: "Microphone", ways: STATION, steps: [
        { until: "tunnel", text: "@goal.tunnel" },
        { until: "service gate", text: "@goal.serviceTune", tilly: ["startled", "@tilly.run"] },
        { until: "station", text: "@goal.run" },
        { until: "+desk key", text: "@goal.desk" },
        { until: "+studio key", text: "@goal.key", tilly: ["curious", ""] },
        { until: "studio", text: "@goal.whistle", tilly: ["sulk", "@tilly.please"] },
        { until: "whistle given", text: "@goal.whistle", decides: true },
        { until: "", text: "", decides: true }] }
};
var shown = -1;

function init() {
    if (SCENES[game.scene()].ways) nav.setup(SCENES[game.scene()].ways);
}

function reached(until) { return until[0] === "+" ? kit.has(until.slice(1)) : until !== "" && kit.flag(until); }

function frame() {
    var here = SCENES[game.scene()], step = 0;
    while (step < here.steps.length - 1 && reached(here.steps[step].until)) step++;
    kit.goal(scene.find(here.steps[step].decides ? decision : here.end), here.steps[step].text);
    if (step === shown) return;
    shown = step;
    var tilly = here.steps[step].tilly;
    if (tilly) kit.share("scene-tilly", { mood: tilly[0], words: tilly[1], since: game.tick() });
}
