// Slides aside when used; `needs` is the item that unlocks it.
let sx = 0;
let sy = 0;
let sz = 0;
let needs = "";
let locked = "@locked";
let hold = 0;

function frame() {
    kit.door(self, { slide: [sx, sy, sz], needs: needs || null, locked: locked, hold: hold, open: "@use.open", close: "@use.close" });
}
