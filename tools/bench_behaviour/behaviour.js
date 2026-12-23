// The bench behaviour in JavaScript: move along x, turn round at the edges.
var EDGE = 5.0;

function frame(entity, dt) {
    var speed = getNum(entity, "transform.velocity.x");
    var x = getNum(entity, "transform.position.x") + speed * dt;
    if ((x > EDGE && speed > 0) || (x < -EDGE && speed < 0))
        setNum(entity, "transform.velocity.x", -speed);
    setNum(entity, "transform.position.x", x);
}
