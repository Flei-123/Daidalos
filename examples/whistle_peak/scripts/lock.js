// Answers to a tune. `knows` is what a visitor has found out by then (kit.clue), "a+b" when
// the tune was found in pieces.
let tune = "sl";
let knows = "";
let flag = "";
let range = 10;

function frame() { kit.tuneLock(self, { tune: tune, needs: ["whistle"].concat(knows.split("+")), flag: flag, range: range }); }
