/* kit.lift: a lift with floors, call buttons, doors, a display, an emergency
 * stop and a power input. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var lifts = {};
    var CREEP = 0.05;           // m/s: braking by the square root alone never arrives
    var BRAKE = 3;              // times the normal rate: emergency stop and power cut
    var HUM_NOISE = 12;
    var BOUNCE_TICKS = 36;

    function start(n, o) {
        var at = node.getPos(+n), was = kit.keep(n);
        var floor = was ? was.floor : o.start;
        node.setPos(+n, at[0], o.floors[floor].y, at[2]);
        return { x: at[0], z: at[2], y: o.floors[floor].y, floor: floor, target: floor, speed: 0,
                 open: o.floors[floor].part ? 0 : 1, stopped: false, shut: {}, bumped: -1000 };
    }

    // Doors slide by `slide` from where they were built; a cabin door also rides.
    function place(lift, door, open, rise) {
        // A door that belongs to a part is named: it is not there when the lift is set up.
        var id = +(typeof door.node === "string" ? scene.find(door.node) : door.node);
        if (!(id > 0)) return;
        var shut = lift.shut[id] || (lift.shut[id] = node.getPos(id));
        var slide = door.slide || [0, 0, 0];
        node.setPos(id, shut[0] + slide[0] * open, shut[1] + rise + slide[1] * open,
                    shut[2] + slide[2] * open);
    }
    function doors(lift, o) {
        var rise = lift.y - o.floors[o.start].y;
        o.doors.forEach(function (door) { place(lift, door, lift.open, rise); });
        o.floors.forEach(function (floor, index) {
            (floor.doors || []).forEach(function (door) {
                place(lift, door, index === lift.floor ? lift.open : 0, 0);
            });
        });
    }

    function pressed(button, text, live) {
        if (button === null || button === undefined) return false;
        return kit.usable(button, { text: live ? text : "No power" }) === "used" && live;
    }
    function buttons(n, lift, o) {
        o.floors.forEach(function (floor, index) {
            if (pressed(floor.button, "Call the lift", o.powered)) lift.target = index;
        });
        o.buttons.forEach(function (b) {
            if (pressed(b.node, o.floors[b.floor].name, o.powered)) lift.target = b.floor;
        });
        if (pressed(o.stop, lift.stopped ? "Release the stop" : "Emergency stop", o.powered))
            lift.stopped = !lift.stopped;
    }

    // Speed towards the target: up at opts.accel, down so that it arrives at rest.
    function drive(lift, o) {
        var goal = o.floors[lift.target].y, left = goal - lift.y, way = Math.sign(left);
        var halted = lift.stopped || !o.powered;
        var want = halted || !way ? 0 : way * Math.max(CREEP, Math.min(o.speed, Math.sqrt(2 * o.accel * Math.abs(left))));
        var rate = (halted ? BRAKE : 1) * o.accel * state.dt;
        lift.speed += kit.clamp(want - lift.speed, -rate, rate);
        var step = lift.speed * state.dt;
        if (!halted && way && step * way >= Math.abs(left)) {
            lift.y = goal;
            lift.speed = 0;
        } else lift.y += step;
        if (lift.speed === 0 && step !== 0) lift.bumped = game.tick();
    }

    function there(floor) { return !floor.part || kit.parts.ready(floor.part); }
    // The part of the floor it stands at or heads for is there; the others are let
    // go once the doors are shut, so nothing vanishes in front of anyone's eyes.
    function parts(lift, o, travelling) {
        var wanted = o.floors[travelling ? lift.target : lift.floor].part;
        if (wanted) kit.parts.load(wanted);
        if (!travelling || lift.open > 0) return;
        o.floors.forEach(function (floor) {
            if (floor.part && floor.part !== wanted) kit.parts.unload(floor.part);
        });
    }

    // Walkers on a lift way stay put until the door is fully open (creature/traverse.cpp).
    function tellDoor(n, lift) {
        var open = lift.open >= 1;
        if (lift.told === open) return;
        lift.told = open;
        kit.share("scene-lift-open-" + +n, open);
    }

    function move(n, lift, o) {
        var goal = o.floors[lift.target].y, travelling = lift.y !== goal || lift.speed !== 0;
        if (lift.y === goal) lift.floor = lift.target;
        parts(lift, o, travelling);
        // The door stays shut until what is behind it has arrived.
        var wait = !travelling && there(o.floors[lift.floor]) ? 1 : 0;
        // Without power a door stays as it is.
        if (o.powered && !lift.stopped) lift.open = kit.clamp(lift.open + (wait ? 1 : -1) * state.dt / o.doorSeconds, 0, 1);
        tellDoor(n, lift);
        if (travelling && (lift.open === 0 || lift.speed !== 0)) drive(lift, o);
        if (lift.y === goal && travelling) {
            lift.floor = lift.target;
            kit.keep(n, { floor: lift.floor });
            kit.noise(n, HUM_NOISE, "lift");
        }
    }

    // Rattle that grows with the speed and a short bounce after arriving; both come from
    // the tick, so a replay repeats them. Whoever stands in the cabin rides them.
    function rattle(lift, o) {
        var t = game.tick(), after = (t - lift.bumped) / BOUNCE_TICKS;
        var bounce = after < 1 ? o.jolt * (1 - after) * Math.sin(after * 4 * Math.PI) : 0;
        return bounce + o.rattle * Math.abs(lift.speed) / o.speed * Math.sin(t * 1.9) * Math.sin(t * 0.47);
    }

    function show(lift, o) {
        var arrow = lift.speed > 0 ? " ^" : lift.speed < 0 ? " v" : "";
        var text = !o.powered ? "" : lift.stopped ? "STOP" : o.floors[lift.floor].name + arrow;
        o.display.forEach(function (d) { node.setText(+d, text); });
    }

    // The floor the cabin is level with or passed last, for the display.
    function passing(lift, o) {
        o.floors.forEach(function (floor, index) {
            if (Math.abs(floor.y - lift.y) < 1) lift.floor = index;
        });
    }

    // Call in moveFloors() on the node of the cabin floor. floors: [{name, y, button, doors, part}],
    // part: the anchor of a scene that loads for this floor (docs/STREAMING.md); door nodes
    // of a part are given by name.
    // buttons: [{node, floor}] inside, doors: [{node, slide}] of the cabin. A cabin node on
    // the power grid (docs/POWER.md) stops without power, as does powered: false. Answers {floor, target, y, speed, open, stopped}.
    kit.lift = function (n, opts) {
        var o = kit.options(opts, { floors: [], start: 0, speed: 3, accel: 1.2, buttons: [], stop: null,
                                    doors: [], display: [], doorSeconds: 1.2, powered: true,
                                    rattle: 0.004, jolt: 0.02 });
        var lift = lifts[+n] || (lifts[+n] = start(n, o));
        var asked = kit.shared("scene-lift-" + +n, null);
        if (asked && asked.seq !== lift.seq) {
            lift.seq = asked.seq;
            if (asked.floor !== undefined) lift.target = asked.floor;
            // A walker knows the height it wants, not the floor's number.
            if (asked.at !== undefined) lift.target = nearest(o.floors, asked.at);
            if (asked.stopped !== undefined) lift.stopped = asked.stopped;
        }
        o.powered = o.powered && kit.powered(n);
        buttons(n, lift, o);
        move(n, lift, o);
        passing(lift, o);
        node.setPos(+n, lift.x, lift.y + rattle(lift, o), lift.z);
        doors(lift, o);
        show(lift, o);
        return { floor: lift.floor, target: lift.target, y: lift.y, speed: lift.speed,
                 open: lift.open, stopped: lift.stopped };
    };

    function nearest(floors, y) {
        var best = 0;
        floors.forEach(function (floor, i) { if (Math.abs(floor.y - y) < Math.abs(floors[best].y - y)) best = i; });
        return best;
    }

    function ask(n, request) {
        var key = "scene-lift-" + +n, last = kit.shared(key, { seq: 0 });
        request.seq = last.seq + 1;
        kit.share(key, request);
    }
    // From any behaviour: send a lift to a floor, or stop and release it.
    kit.liftCall = function (n, floor) { ask(n, { floor: floor }); };
    kit.liftStop = function (n, on) { ask(n, { stopped: on !== false }); };
})();
)JS"
