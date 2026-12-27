// Writes `words` on the screen `screen` once the run is `at` seconds old, letter by letter.
let screen = "";
let words = "";
let at = 0;

var time = 0, HEIGHT = 34, LETTER = 0.11;

function frame() {
    time += state.dt;
    if (time < at) return;
    var shown = words.slice(0, 1 + Math.floor((time - at) / LETTER));
    gui.screen(screen);
    var size = gui.size();
    gui.text((size[0] - gui.textWidth(words, HEIGHT)) / 2, size[1] - HEIGHT - 20, shown, HEIGHT, 0xFFFFF2D0);
    gui.screen("");
}
