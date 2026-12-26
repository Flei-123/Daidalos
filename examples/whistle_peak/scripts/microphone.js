// Where the chapter ends: the whistle is hung up.
function frame() {
    if (kit.flag("whistle given")) return;
    if (kit.usable(self, { text: "@use.microphone", needs: "whistle", locked: "@locked.microphone" }) !== "used") return;
    kit.take("whistle");
    kit.flag("whistle given", true);
    kit.forget(self);
}
