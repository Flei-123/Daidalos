// Moved by whoever has the say (the host, or a single player); a guest is told.
var SIDEWAYS = 3, SPEED = 2;
var shutAt = null;

function frame() {
    var at = node.getPos(self);
    if (shutAt === null) shutAt = at[0];
    if (!kit.net.isGuest()) {
        var goal = shutAt + (kit.shared("run-door-open", false) ? SIDEWAYS : 0);
        var x = at[0] + kit.clamp(goal - at[0], -SPEED * state.dt, SPEED * state.dt);
        node.setPos(self, x, at[1], at[2]);
    }
    kit.net.sync(self);
}
