// Slides aside when used; `needs` is what unlocks it, "a+b" for two things.
let sx = 0;
let sy = 0;
let sz = 0;
let needs = "";
let locked = "@locked";
let hold = 0;

function frame() {
    kit.door(self, { slide: [sx, sy, sz], needs: needs ? needs.split("+") : null, locked: locked, hold: hold, open: "@use.open", close: "@use.close" });
}
