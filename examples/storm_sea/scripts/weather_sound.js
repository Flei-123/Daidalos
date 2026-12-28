// Wind, rain and sea, louder with the storm. Each sound swells and dies away by itself,
// so the next one begins before the last one has ended and no seam is heard.
var SOUNDS = [
    { name: "wind", every: 5.0, from: 0.0, quiet: 0.10 },
    { name: "rain", every: 5.2, from: 0.2, quiet: 0.0 },
    { name: "sea",  every: 4.1, from: 0.0, quiet: 0.18 },
];
var waited;

function init() { waited = SOUNDS.map(function (s) { return s.every; }); }

function update(dt) {
    var strength = storm.strength();
    SOUNDS.forEach(function (s, i) {
        waited[i] += dt;
        if (waited[i] < s.every) return;
        waited[i] = 0;
        var volume = s.quiet + (1 - s.quiet) * Math.max(0, (strength - s.from) / (1 - s.from));
        if (volume > 0.01) audio.play(s.name, volume, 0.92 + 0.2 * Math.random());
    });
}
