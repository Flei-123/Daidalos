// Writes `words` on the screen `screen` once the run is `at` seconds old, letter by letter.
let screen = "";
let words = "";
let at = 0;

var time = 0, HEIGHT = 34, LETTER = 0.11;

function frame() {
    time += state.dt;
    if (time < at) return;
    var shown = words.slice(0, 1 + Math.floor((time - at) / LETTER));
    // as wide as the whole line, so the letters do not move while they appear
    ui.show(ui.column({ id: "film-words " + screen, anchor: "bottom", margin: 20 }, [
        ui.text({ text: shown, size: HEIGHT, color: "#d0f2ff", width: ui.textWidth(words, HEIGHT) + 4 })
    ]), { screen: screen });
}
