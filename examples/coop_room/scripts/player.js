// The body of one player: walked here when the slot is ours, else it shows
// what the other machine does.
let slot = 0;

function frame() {
    var room = kit.net.status();
    if (room === "searching") return;       // the slot is not known yet
    if (slot === kit.net.me()) {
        if (kit.shared("scene-typing", false)) return;
        kit.walk(self, { speed: 3, jump: 0 });
        kit.use(self);
        kit.net.player(self);
    } else if (room !== "off") {
        kit.net.avatar(self, slot);
    }
}
