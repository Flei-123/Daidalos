// A picture or an organ: shows a tune and plays it.
let tune = "sl";
let item = "tune";
let text = "@use.look";
let sound = "organ";
var NOTE = { s: 0.35, l: 0.8 };
var at = -1, next = 0;

function frame() {
    var showing = kit.clue(self, { tune: tune, item: item, text: text });
    if (!showing) { at = -1; return; }
    if (at < 0) {
        at = next = 0;
        kit.caption("@sound." + sound, { at: self });
    }
    var due = 0;
    for (var i = 0; i < next; i++) due += NOTE[tune[i]];
    if (next < tune.length && at >= due) {
        kit.sound(self, { play: sound + (tune[next] === "l" ? "_long" : "_short"), radius: 12 });
        next++;
    }
    at += state.dt;
}
