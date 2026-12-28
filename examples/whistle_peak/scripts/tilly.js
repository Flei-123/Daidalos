// She stands far below the ground and is seen on the one television nearest to the player.
// Other behaviours ask her for something with the store key scene-tilly {mood, words, since}.
var REACH = 26, SECONDS = 6, STILL_WITHIN = 14;
var screens = [], on = null;

function init() {
    for (var i = 0, tv; +(tv = scene.find("TV" + i)) > 0; i++) screens.push(tv);
}

function nearest(player) {
    var best = null, distance = REACH;
    screens.forEach(function (tv) {
        var d = kit.distance(tv, player);
        if (d < distance) { best = tv; distance = d; }
    });
    return best;
}

// Very still is the warning: something that hunts is near.
function danger(player) {
    var parade = scene.find("Parade");
    return kit.shared("scene-parade", "off") !== "off" && kit.distance(parade, player) < STILL_WITHIN;
}

function write(tv, words) {
    gui.screen(node.getStr(+tv, "node.name"));
    var size = gui.size(), height = 26;
    gui.text((size[0] - gui.textWidth(words, height)) / 2, size[1] - height - 14, words, height, 0xFFFFF2D0);
    gui.screen("");
}

function frame() {
    var player = scene.find("Player"), tv = kit.flag("gate") && !kit.flag("screens off") ? nearest(player) : null;
    if (+tv !== +on) {
        if (on) node.setNum(+on, "screen.brightness", 0);
        if (tv) node.setNum(+tv, "screen.brightness", 1.1);
        on = tv;
    }
    if (!tv) return;
    var asked = kit.shared("scene-tilly", null);
    var fresh = asked && (game.tick() - asked.since) * state.dt < SECONDS;
    var whistled = kit.shared("scene-tune", null);
    if (danger(player)) kit.clip(self, "still");
    else if (fresh && asked.mood !== "happy") kit.clip(self, asked.mood);
    else kit.clip(self, whistled && whistled.notes ? "whistle" : "idle");
    if (fresh && asked.words) write(tv, asked.words);
}
