// Something to take along; `extra` marks what the story does not need.
let item = "key";
let text = "@take.key";
let extra = false;

function frame() { kit.pickup(self, { item: item, text: text, extra: extra }); }
