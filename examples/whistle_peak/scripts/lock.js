// Answers to a tune. `knows` is what a visitor has found out by then (kit.clue).
let tune = "sl";
let knows = "";
let flag = "";
let range = 10;

function frame() { kit.tuneLock(self, { tune: tune, needs: ["whistle", knows], flag: flag, range: range }); }
