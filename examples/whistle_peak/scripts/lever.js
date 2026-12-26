// Works once: what it has switched on stays on.
let flag = "";
let text = "@use.lever";
let hold = 0;

function frame() {
    if (kit.flag(flag)) return;
    if (kit.lever(self, { flag: flag, text: text, hold: hold })) kit.forget(self);
}
