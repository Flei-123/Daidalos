// Something loud to leave behind: wound up, it plays for a while and draws a listener.
let radius = 24;
let seconds = 8;
let text = "@use.musicbox";
let caption = "@sound.musicbox";
var left = 0, beat = 0;

function frame() {
    if (kit.usable(self, { text: text, extra: true }) === "used") { left = seconds; beat = 0; }
    if (left <= 0) return;
    left -= state.dt;
    if ((beat -= state.dt) > 0) return;
    beat = 2;
    kit.sound(self, { play: "organ_short", radius: radius, kind: "music", caption: caption });
}
