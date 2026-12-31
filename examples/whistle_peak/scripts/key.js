// Something to take along; `extra` marks what the story does not need.
let item = "key";
let text = "@take.key";
let extra = false;
let needs = "";          // what has to be carried before it can be taken
let locked = "@locked";

function frame() {
    if (needs && !kit.has(needs)) {
        kit.usable(self, { text: text, needs: needs, locked: locked });
        return;
    }
    kit.pickup(self, { item: item, text: text, extra: extra });
}
