// The first drum is set off after a moment; every explosion lights the drums within
// its reach a little later, the farther the later.
const FIRST = "Drum_00", WAIT = 1.5, REACH = 6.5;
const PER_METRE = 0.08, FUSE = 0.18;
const LAMP = 150, LAMP_FADES = 3.2;

let clock = 0.0;
let drums = null;

function gather() {
    const list = [];
    for (let i = 0; i < 64; ++i) {
        const name = (i < 10 ? "0" : "") + i;
        const body = scene.find("Drum_" + name);
        if (!body) break;
        list.push({ body: body, boom: scene.find("Boom_" + name), at: null, gone: false });
    }
    if (list.length) list[0].at = WAIT;
    return list;
}

function explode(drum) {
    drum.gone = true;
    const here = drum.body.transform.position;
    node.setNum(drum.body, "renderer.enabled", 0);
    node.setNum(drum.boom, "emitter.enabled", 1);
    node.setNum(drum.boom, "light.enabled", 1);
    game.burst("explosion", here.x, here.y, here.z);
    game.shake(0.6, 24);
    for (const other of drums) {
        if (other.gone) continue;
        const there = other.body.transform.position;
        const far = Math.hypot(there.x - here.x, there.z - here.z);
        const when = clock + FUSE + far * PER_METRE;
        if (far <= REACH && (other.at === null || when < other.at)) other.at = when;
    }
}

function frame() {
    clock += state.dt;
    if (!drums) drums = gather();
    for (const drum of drums) {
        if (!drum.gone && drum.at !== null && clock >= drum.at) explode(drum);
        if (drum.gone) node.setNum(drum.boom, "light.intensity", LAMP * Math.exp(-LAMP_FADES * (clock - drum.at)));
    }
}
