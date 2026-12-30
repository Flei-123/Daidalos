// H opens a room, J types the code of one, Enter joins it.
var LETTERS = "abcdefghjklmnpqrstuvwxyz23456789";
var CODE_LENGTH = 6;
var typed = null;       // the code being typed, null when not typing

function type() {
    for (var i = 0; i < LETTERS.length; i++)
        if (kit.pressed(LETTERS[i]) && typed.length < CODE_LENGTH) typed += LETTERS[i].toUpperCase();
    if (kit.pressed("enter") && typed.length === CODE_LENGTH) {
        kit.net.join(typed);
        typed = null;
    } else if (kit.pressed("escape")) {
        typed = null;
    }
}

function words(room) {
    if (typed !== null) return "Code: " + typed + "_";
    if (room === "hosting") return "Room " + kit.net.code() + (kit.net.here(1) ? "  (2 players)" : "  waiting");
    if (room === "searching") return "Looking for the room...";
    if (room === "joined") return "Joined";
    return (room === "failed" ? "No room. " : "") + "H: open a room   J: join one";
}

function frame() {
    var room = kit.net.status();
    var idle = room === "off" || room === "failed";
    if (typed !== null) type();
    else if (idle && kit.pressed("j")) typed = "";
    else if (idle && kit.pressed("h")) kit.net.host();
    kit.share("scene-typing", typed !== null);
    ui.show(ui.text({ id: "lobby", anchor: "top", text: words(kit.net.status()) }));
}
