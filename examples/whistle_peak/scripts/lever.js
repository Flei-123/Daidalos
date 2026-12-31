// Works once: what it has switched on stays on.
let flag = "";
let text = "@use.lever";
let hold = 0;
let needs = "";
let locked = "@locked";

function frame() {
    if (kit.flag(flag)) return;
    if (kit.lever(self, { flag: flag, text: text, hold: hold, needs: needs || null, locked: locked })) kit.forget(self);
}
