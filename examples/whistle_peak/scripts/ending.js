// After the whistle has been given: words, lights on the road, black.
var BEATS = [[2.5, "@end.thanks"], [8, "@end.open"]];
var LIGHTS_FROM = 11, PER_LIGHT = 0.7, BLACK = 18, OVER = 20;
var time = 0, beat = 0, lit = 0;

function frame() {
    if (!kit.flag("whistle given")) return;
    time += state.dt;
    if (beat < BEATS.length && time > BEATS[beat][0]) kit.caption(BEATS[beat++][1], { seconds: 5 });
    var car = scene.find("Headlights" + lit);
    if (+car > 0 && time > LIGHTS_FROM + lit * PER_LIGHT) {
        scene.children(car).forEach(function (bulb) { node.setStr(+bulb, "material", "headlight.daimat"); });
        lit++;
    }
    if (time > BLACK) {
        var size = gui.size(), dark = Math.min(255, Math.floor((time - BLACK) * 200));
        gui.rect(0, 0, size[0], size[1], dark * 0x1000000);
    }
    if (time > OVER) game.win("chapter 1");
}
