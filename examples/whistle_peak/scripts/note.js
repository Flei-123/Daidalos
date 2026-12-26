// A paper: used, its words are on the screen for a while.
let words = "";

function frame() {
    if (kit.usable(self, { text: "@use.read", extra: true }) === "used") kit.caption(words, { seconds: 9 });
}
