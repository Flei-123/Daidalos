// Either player may pull it; the host decides what follows.
function frame() {
    if (kit.net.usable(self, { text: "Door" }) !== "used") return;
    var open = !kit.shared("run-door-open", false);
    kit.share("run-door-open", open);
    kit.net.set("door-open", open);
}
