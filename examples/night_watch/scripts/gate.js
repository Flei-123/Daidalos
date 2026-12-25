// Slides aside while the power is on.
var shut = null, open = 0;

function frame() {
    if (!shut) shut = node.getPos(+self);
    open = kit.clamp(open + (kit.flag("power") ? state.dt : -state.dt), 0, 1);
    node.setPos(+self, shut[0] + 1.7 * open, shut[1], shut[2]);
}
