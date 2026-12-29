// Lightning where a film wants it: the moment this node comes up from below the ground,
// one strikes at its place (`Bolt.transform.position 0:0,-1,0 1.4:-300,1,-500 ease=hold`).
var below;

function init() { below = true; }

function update() {
    var at = node.getPos(self);
    if (below && at[1] > 0) storm.strike(at[0], at[2]);
    below = at[1] <= 0;
}
