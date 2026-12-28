// After the whistle has been given: words, then the lights, then black. Who got it decides
// which lights: those of the visitors on the road come on, or those of the park go out.
var OPENS = { reason: "the park opens", tilly: ["proud", ""], words: [[2.5, "@end.thanks"], [8, "@end.open"]], lights: arrive, count: 8 };
var CLOSES = { reason: "the park sleeps", tilly: ["still", "@tilly.alone"],
               words: [[2, "@end.whistles"], [6.5, "@end.goodNight"], [11, "@end.closed"]], lights: goOut, count: 3 };
var LIGHTS_FROM = 11, LIGHTS_FOR = 5.6, BLACK = 18, OVER = 20;      // seconds
var LAMPS = ["StaffLamp", "HallLamp", "StudioLamp"];
var time = 0, beat = 0, lit = 0;

function arrive(number) {
    scene.children(scene.find("Headlights" + number)).forEach(function (bulb) {
        node.setStr(+bulb, "material", "headlight.daimat");
    });
}

function goOut(number) {
    node.setNum(scene.find(LAMPS[number]), "light.enabled", 0);
    if (number === LAMPS.length - 1) kit.flag("screens off", true);
}

function frame() {
    if (!kit.flag("whistle given")) return;
    var end = kit.flag("whistle returned") ? CLOSES : OPENS;
    if (time === 0) kit.share("scene-tilly", { mood: end.tilly[0], words: end.tilly[1], since: game.tick() });
    time += state.dt;
    if (beat < end.words.length && time > end.words[beat][0]) kit.say(end.words[beat++][1], { seconds: 4.5 });
    if (lit < end.count && time > LIGHTS_FROM + lit * LIGHTS_FOR / end.count) end.lights(lit++);
    if (time > BLACK) {
        var dark = Math.min(1, (time - BLACK) * 200 / 255);
        ui.show(ui.box({ id: "fade-out", width: "100%", height: "100%", layer: 5,
                         background: "rgba(0,0,0," + dark.toFixed(3) + ")" }));
    }
    if (time > OVER) game.win(end.reason);
}
