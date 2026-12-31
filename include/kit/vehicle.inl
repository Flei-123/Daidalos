/* kit.drive and kit.tireMarks: driving a vehicle (docs/SCRIPTING.md, Vehicles). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var cars = {}, tracks = {};
    var CREEP = 0.5;            // m/s below which the brake pedal asks for reverse
    var MARK_LENGTH = 0.6, MARK_OVERLAP = 0.12, MARK_SLIP = 1.0;       // metres; m/s
    var LONGEST_MARK = 3;       // metres: a wheel that was moved further did not roll there
    var SKID_FULL = 9;          // m/s of slip at which a skid is loudest

    function thing(n) { return n.vehicle ? n : globalThis.__wrapSelf(+n); }
    function slipOf(w) { return w.sliding ? Math.sqrt(w.slip * w.slip + w.sideSlip * w.sideSlip) : 0; }
    function toward(from, to, step) { return from + kit.clamp(to - from, -step, step); }

    // W/S or up/down, A/D or left/right, space; on a pad the triggers, the left stick and A.
    function pedals(speed) {
        var pad = input.pad(), on = pad.connected || pad.lx || pad.rt || pad.lt;
        var ahead = Math.max(input.key("w") || input.key("up") ? 1 : 0, on ? pad.rt : 0);
        var back = Math.max(input.key("s") || input.key("down") ? 1 : 0, on ? pad.lt : 0);
        var side = (input.key("d") || input.key("right") ? 1 : 0) - (input.key("a") || input.key("left") ? 1 : 0);
        if (speed < -CREEP) return { throttle: -back, brake: ahead, steer: side || (on ? pad.lx : 0), analog: !side };
        var reverse = speed < CREEP && ahead === 0;
        return { throttle: ahead - (reverse ? back : 0), brake: reverse ? 0 : back, steer: side || (on ? pad.lx : 0), analog: !side && on };
    }

    function sounds(n, me, o, wheels, p) {
        if (o.engine) {
            if (me.engine === undefined) me.engine = audio.play(o.engine, { follow: +n });
            audio.param(me.engine, "rpm", n.vehicle.rpm);
            audio.param(me.engine, "load", Math.abs(p.throttle));
        }
        if (o.skid) {
            if (me.skid === undefined) me.skid = audio.play(o.skid, { follow: +n, volume: 0 });
            var slip = 0;
            wheels.forEach(function (w) { slip = Math.max(slip, physics.matter(w.ground) === "stone" ? slipOf(w) : 0); });
            me.squeal = toward(me.squeal || 0, kit.clamp(slip / SKID_FULL, 0, 1), 0.12);
            audio.volume(me.skid, me.squeal);
        }
    }

    // Drives the vehicle of node n from keys or pad; call it every tick.
    //   steady: m/s at which half of the steering is left, so that it can be driven fast with keys
    //   turn:   full steering per second with keys
    //   marks:  a .daimat, tyre marks (kit.tireMarks); engine, skid: looping events of the bank
    // Answers { speed, throttle, steer, brake, handbrake, wheels }.
    kit.drive = function (n, opts) {
        var o = kit.options(opts, { steady: 15, turn: 3.5, marks: "", engine: "", skid: "" });
        n = thing(n);
        var me = cars[+n] || (cars[+n] = { steer: 0 });
        var car = n.vehicle, speed = car.speed, wheels = car.wheels;
        var p = pedals(speed);
        var limit = 1 / (1 + speed * speed / (o.steady * o.steady));
        me.steer = p.analog ? p.steer : toward(me.steer, p.steer, o.turn * state.dt);
        var hand = input.key("space") ? 1 : 0;
        var out = { speed: speed, throttle: p.throttle, steer: me.steer * limit, brake: p.brake, handbrake: hand, wheels: wheels };
        car.drive(out.throttle, out.steer, out.brake, out.handbrake);
        if (o.marks) kit.tireMarks(n, o.marks);
        sounds(n, me, o, wheels, out);
        return out;
    };

    // Leaves the marks of sliding wheels, one decal per piece of way. The picture runs along its height.
    // opts.width: metres; opts.life, opts.fade: seconds.
    kit.tireMarks = function (n, material, opts) {
        var o = kit.options(opts, { width: 0.2, life: 40, fade: 10, opacity: 0.85 });
        var last = tracks[+n] || (tracks[+n] = []);
        thing(n).vehicle.wheels.forEach(function (w, i) {
            var from = last[i], at = w.position;
            if (!w.contact || slipOf(w) < MARK_SLIP) { last[i] = null; return; }
            if (!from) { last[i] = at; return; }
            var dx = at[0] - from[0], dy = at[1] - from[1], dz = at[2] - from[2], gone = Math.sqrt(dx * dx + dy * dy + dz * dz);
            if (gone < MARK_LENGTH) return;
            last[i] = at;
            if (gone > LONGEST_MARK) return;
            var middle = [(at[0] + from[0]) / 2, (at[1] + from[1]) / 2, (at[2] + from[2]) / 2];
            var floor = physics.raycast(middle, [0, -1, 0], 1, { ignore: +n });
            if (!floor) return;
            kit.decal(material, { at: floor.point, normal: floor.normal, on: floor.node, size: [o.width, gone + MARK_OVERLAP],
                                  turn: Math.atan2(-dx, -dz), life: o.life, fade: o.fade,
                                  opacity: o.opacity * kit.clamp(slipOf(w) / (4 * MARK_SLIP), 0.3, 1) });
        });
    };
})();
)JS"
