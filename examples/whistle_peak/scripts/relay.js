// Several switches, one effect: gives `item` once every flag of `flags` ("a+b") is set, so that
// a door or the breaker can ask for it like for any other thing.
let flags = "";
let item = "relay";
let found = "";

function isSet(flag) { return kit.flag(flag); }     // not passed directly: a second argument would set the flag

function frame() {
    if (kit.has(item) || !flags.split("+").every(isSet)) return;
    kit.give(item);
    if (found) kit.caption(found);
}
