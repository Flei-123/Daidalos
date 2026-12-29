// The fuse box of the coaster: wants a fuse, a running generator and the points set.
function init() { if (kit.has("coaster power")) kit.flag("coaster", true); }

function frame() {
    if (kit.has("coaster power")) return;
    if (kit.usable(self, { text: "@use.fuse", needs: ["fuse", "generator running", "track set"], locked: "@locked.breaker",
                           gives: "coaster power" }) !== "used") return;
    kit.give("coaster power");
    kit.flag("coaster", true);
    kit.forget(self);
    kit.sound(self, { play: "gate", radius: 18, caption: "@sound.coaster" });
}
