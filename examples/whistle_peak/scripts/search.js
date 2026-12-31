// A spot on something that stands there: searched, it yields `item`. `needs`: items ("a+b")
// without which it stays shut. The furniture stays, only the spot is spent.
let item = "find";
let text = "@use.search";
let needs = "";
let locked = "@locked";
let found = "";

function frame() {
    if (kit.has(item)) return;
    if (kit.usable(self, { text: text, hold: 0.8, needs: needs ? needs.split("+") : null, locked: locked, gives: item }) !== "used") return;
    kit.give(item);
    kit.forget(self);
    if (found) kit.caption(found);
}
