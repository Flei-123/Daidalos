/*
 * The JavaScript object model, in ONE place.
 *
 * This string is evaluated in every behaviour's context before the behaviour
 * itself runs. It is what turns the engine's flat bindings - node.setPos(id,
 * x, y, z) - into the spelling anybody coming from Unity or Godot already
 * knows: self.transform.position.x, self.light.intensity, self.text.value.
 *
 * WHY IT IS A HEADER AND NOT A STRING IN THE EDITOR
 * It used to be a C literal inside examples/editor_demo.cpp, with a SECOND
 * copy in tests/test_objmodel.cpp whose own comment admitted "a copy in a
 * test is a copy that goes stale". One file, included by both, cannot drift.
 *
 * THE TWO RULES THIS FILE LIVES BY
 *   1. Everything here is sugar. Every property below ends in a binding the
 *      engine already had; there is no second way into the engine.
 *   2. Nothing that used to work may stop working. Node.valueOf() returns the
 *      raw id, so body.setVel(self, ...) written a year ago still runs, and
 *      self.position / self.velocity / self.text = "..." all still mean what
 *      they meant before components existed.
 */
#ifndef DAI_PRELUDE_H
#define DAI_PRELUDE_H

static const char *const DAI_JS_PRELUDE = R"JS(
// ---- Daidalos object model (installed before every behaviour) -------------
// self.transform.position.x, self.light.intensity, scene.find("X").transform -
// the Unity spelling. Everything here ends in the same node.*/body.* calls the
// engine has always had; this is sugar, and it is the good kind: the kind that
// costs one indirection and removes an argument you had to remember.
(function () {
    function V3(node, which) { this.__n = node; this.__w = which; }
    // Only position for now: the engine binds getPos/setPos and
    // nothing for scale, and a getter that calls a binding which
    // does not exist throws on the first read.
    function get3(n, w) { return node.getPos(n); }
    function set3(n, w, x, y, z) { node.setPos(n, x, y, z); }
    ["x", "y", "z"].forEach(function (name, i) {
        Object.defineProperty(V3.prototype, name, {
            get: function () { return get3(this.__n, this.__w)[i]; },
            set: function (v) {
                var c = get3(this.__n, this.__w);
                c[i] = v;
                set3(this.__n, this.__w, c[0], c[1], c[2]);
            }
        });
    });
    // A vector prints and compares like the array it is.
    V3.prototype.toString = function () {
        var c = get3(this.__n, this.__w);
        return "(" + c[0].toFixed(3) + ", " + c[1].toFixed(3) + ", " + c[2].toFixed(3) + ")";
    };
    V3.prototype.set = function (x, y, z) { set3(this.__n, this.__w, x, y, z); return this; };
    V3.prototype.add = function (x, y, z) {
        var c = get3(this.__n, this.__w);
        set3(this.__n, this.__w, c[0] + x, c[1] + (y || 0), c[2] + (z || 0));
        return this;
    };

    // ---- the generic property bridge -------------------------------------
    // Everything a component is - a light's range, a camera's field of view,
    // the words in a Text - is a field of the node in the document, and the
    // host reaches all of them by NAME. One binding instead of forty, and a
    // component added to the editor tomorrow needs no new binding at all.
    //
    // A host that predates the bridge (an old editor, a test harness) simply
    // does not have these functions. Reading a property then answers 0 or ""
    // instead of throwing, because a behaviour that dies on line one because
    // the engine is a version behind is worse than one that reads a zero.
    var hasProps = (typeof node.getNum === "function");
    function pget(n, p, d) { return hasProps ? node.getNum(n, p) : d; }
    function pset(n, p, v) { if (hasProps) node.setNum(n, p, +v); }
    function vget(n, p) { return hasProps ? node.getVec(n, p) : [0, 0, 0]; }
    function vset(n, p, v) {
        if (!hasProps) return;
        if (typeof v === "number") { node.setVec(n, p, v, v, v); return; }
        var x = (v[0] !== undefined) ? v[0] : (v.x || 0);
        var y = (v[1] !== undefined) ? v[1] : (v.y || 0);
        var z = (v[2] !== undefined) ? v[2] : (v.z || 0);
        node.setVec(n, p, x, y, z);
    }
    function sget(n, p) { return hasProps ? node.getStr(n, p) : ""; }
    function sset(n, p, v) { if (hasProps) node.setStr(n, p, "" + v); }

    function defNum(cls, name, prop) {
        Object.defineProperty(cls.prototype, name, {
            get: function () { return pget(this.__n, prop, 0); },
            set: function (v) { pset(this.__n, prop, v); }
        });
    }
    function defBool(cls, name, prop) {
        Object.defineProperty(cls.prototype, name, {
            get: function () { return pget(this.__n, prop, 0) !== 0; },
            set: function (v) { pset(this.__n, prop, v ? 1 : 0); }
        });
    }
    function defVec(cls, name, prop) {
        Object.defineProperty(cls.prototype, name, {
            get: function () { return vget(this.__n, prop); },
            set: function (v) { vset(this.__n, prop, v); }
        });
    }
    function defStr(cls, name, prop) {
        Object.defineProperty(cls.prototype, name, {
            get: function () { return sget(this.__n, prop); },
            set: function (v) { sset(this.__n, prop, v); }
        });
    }

    function Transform(n) { this.__n = n; }
    Object.defineProperty(Transform.prototype, "position", {
        get: function () { return new V3(this.__n, 0); },
        set: function (v) {
            if (v instanceof V3) { var c = get3(v.__n, v.__w); node.setPos(this.__n, c[0], c[1], c[2]); }
            else node.setPos(this.__n, v[0] || v.x || 0, v[1] || v.y || 0, v[2] || v.z || 0);
        }
    });
    Object.defineProperty(Transform.prototype, "rotation", {
        get: function () { return node.getRot(this.__n); },
        set: function (q) { node.setRot(this.__n, q[0], q[1], q[2], q[3]); }
    });
    // Yaw in DEGREES, because that is the number anyone actually has in mind.
    Object.defineProperty(Transform.prototype, "yaw", {
        get: function () {
            var q = node.getRot(this.__n);
            return Math.atan2(2 * (q[3] * q[1] + q[0] * q[2]),
                              1 - 2 * (q[1] * q[1] + q[0] * q[0])) * 180 / Math.PI;
        },
        set: function (deg) {
            var h = deg * Math.PI / 360;
            node.setRot(this.__n, 0, Math.sin(h), 0, Math.cos(h));
        }
    });
    defVec(Transform, "scale", "transform.scale");
    Transform.prototype.translate = function (x, y, z) {
        var c = node.getPos(this.__n);
        node.setPos(this.__n, c[0] + x, c[1] + (y || 0), c[2] + (z || 0));
        return this;
    };
    Transform.prototype.toString = function () { return "Transform(" + this.__n + ")"; };

    // ---- Rigidbody -------------------------------------------------------
    // Velocity and impulses come from the PLAY host (the live simulation);
    // mass, friction and the constraints come from the document. Both are the
    // same component to anyone using it, which is the point.
    function Rigidbody(n) { this.__n = n; }
    Object.defineProperty(Rigidbody.prototype, "velocity", {
        get: function () { return body.getVel(this.__n); },
        set: function (v) {
            var x = (v[0] !== undefined) ? v[0] : (v.x || 0);
            var y = (v[1] !== undefined) ? v[1] : (v.y || 0);
            var z = (v[2] !== undefined) ? v[2] : (v.z || 0);
            body.setVel(this.__n, x, y, z);
        }
    });
    Object.defineProperty(Rigidbody.prototype, "grounded", {
        get: function () { return body.grounded(this.__n); }
    });
    Rigidbody.prototype.impulse = function (x, y, z) { body.impulse(this.__n, x, y, z); return this; };
    Rigidbody.prototype.setVelocity = function (x, y, z) { body.setVel(this.__n, x, y, z); return this; };
    defNum(Rigidbody, "density", "rigidbody.density");
    defNum(Rigidbody, "friction", "rigidbody.friction");
    defNum(Rigidbody, "kineticFriction", "rigidbody.kineticFriction");
    defNum(Rigidbody, "rollingFriction", "rigidbody.rollingFriction");
    defStr(Rigidbody, "surface", "rigidbody.surface");
    defVec(Rigidbody, "torque", "rigidbody.torque");
    defNum(Rigidbody, "restitution", "rigidbody.restitution");
    defNum(Rigidbody, "motion", "rigidbody.motion");
    defBool(Rigidbody, "trigger", "rigidbody.trigger");
    defBool(Rigidbody, "enabled", "rigidbody.enabled");
    Rigidbody.prototype.toString = function () { return "Rigidbody(" + this.__n + ")"; };

    // ---- Vehicle and wheels ---------------------------------------------
    // Pedals are held until the next drive(). steer: -1 left .. 1 right.
    function Vehicle(n) { this.__n = n; }
    Vehicle.prototype.drive = function (throttle, steer, brake, handbrake) {
        body.drive(this.__n, throttle || 0, steer || 0, brake || 0, handbrake || 0);
        return this;
    };
    ["speed", "rpm", "gear"].forEach(function (name, i) {
        Object.defineProperty(Vehicle.prototype, name, {
            get: function () {
                var state = body.vehicleState(this.__n);
                return state ? state[i] : 0;
            }
        });
    });
    // One entry per wheel, in the order of the wheel nodes.
    Object.defineProperty(Vehicle.prototype, "wheels", {
        get: function () {
            var all = [], w;
            while ((w = body.wheelState(this.__n, all.length)) !== null)
                all.push({ contact: w[0] === 1, sliding: w[1] === 1, load: w[2], slip: w[3], sideSlip: w[4],
                           travel: w[5], position: [w[6], w[7], w[8]], ground: w[9] ? new Node(w[9]) : null });
            return all;
        }
    });
    defNum(Vehicle, "engineTorque", "vehicle.engineTorque");
    defNum(Vehicle, "brakeTorque", "vehicle.brakeTorque");
    defNum(Vehicle, "suspensionTravel", "vehicle.suspensionTravel");
    defNum(Vehicle, "suspensionFrequency", "vehicle.suspensionFrequency");
    defNum(Vehicle, "suspensionDamping", "vehicle.suspensionDamping");
    defNum(Vehicle, "antiRoll", "vehicle.antiRoll");
    defNum(Vehicle, "tireGrip", "vehicle.tireGrip");
    defNum(Vehicle, "tireSlide", "vehicle.tireSlide");
    defBool(Vehicle, "antiLock", "vehicle.antiLock");
    defBool(Vehicle, "traction", "vehicle.traction");
    defBool(Vehicle, "enabled", "vehicle.enabled");
    Vehicle.prototype.toString = function () { return "Vehicle(" + this.__n + ")"; };

    function Wheel(n) { this.__n = n; }
    defNum(Wheel, "radius", "wheel.radius");
    defNum(Wheel, "width", "wheel.width");
    defNum(Wheel, "steer", "wheel.steer");
    defBool(Wheel, "driven", "wheel.driven");
    defBool(Wheel, "handbrake", "wheel.handbrake");
    defBool(Wheel, "enabled", "wheel.enabled");
    Wheel.prototype.toString = function () { return "Wheel(" + this.__n + ")"; };

    // ---- Camera ----------------------------------------------------------
    function Camera(n) { this.__n = n; }
    defNum(Camera, "mode", "camera.mode");          // 0 none, 1 perspective, 2 ortho
    defNum(Camera, "fov", "camera.fov");
    defNum(Camera, "size", "camera.size");
    defStr(Camera, "effects", "camera.effects");    // "quality=high occlusion=gtao"
    defBool(Camera, "enabled", "camera.enabled");
    Object.defineProperty(Camera.prototype, "orthographic", {
        get: function () { return pget(this.__n, "camera.mode", 0) === 2; },
        set: function (v) { pset(this.__n, "camera.mode", v ? 2 : 1); }
    });
    Camera.prototype.toString = function () { return "Camera(" + this.__n + ")"; };

    // ---- Light -----------------------------------------------------------
    function Light(n) { this.__n = n; }
    defNum(Light, "mode", "light.mode");            // 0 none, 1 point, 2 spot, 3 sun, 4 area
    defNum(Light, "range", "light.range");
    defNum(Light, "intensity", "light.intensity");
    defNum(Light, "cone", "light.cone");
    defNum(Light, "width", "light.width");
    defNum(Light, "height", "light.height");
    defNum(Light, "flicker", "light.flicker");
    defNum(Light, "shadow", "light.shadow");
    defNum(Light, "pattern", "light.pattern");
    defStr(Light, "group", "light.group");
    defBool(Light, "reflected", "light.reflected");
    defVec(Light, "color", "light.color");
    defBool(Light, "bake", "light.bake");
    defBool(Light, "enabled", "light.enabled");
    Light.prototype.toString = function () { return "Light(" + this.__n + ")"; };

    // ---- Text ------------------------------------------------------------
    // `self.text = "score: 3"` still works, so every HUD script written before
    // components existed keeps running. It is the SAME component either way -
    // the setter is a shortcut for self.text.value.
    function Text(n) { this.__n = n; }
    defStr(Text, "value", "text.value");
    defNum(Text, "size", "text.size");
    defNum(Text, "anchor", "text.anchor");
    defVec(Text, "color", "text.color");
    defBool(Text, "enabled", "text.enabled");
    Text.prototype.set = function (t) { node.setText(this.__n, "" + t); return this; };
    Text.prototype.toString = function () { return sget(this.__n, "text.value"); };

    // ---- Image -----------------------------------------------------------
    function Image(n) { this.__n = n; }
    defStr(Image, "asset", "image.asset");
    defVec(Image, "size", "image.size");
    defBool(Image, "enabled", "image.enabled");
    Image.prototype.toString = function () { return "Image(" + this.__n + ")"; };

    function Node(n) { this.__n = n; }
    // THE line that keeps every older script working: where a number is
    // wanted - body.setVel(self, ...) - JavaScript asks for one, and gets it.
    Node.prototype.valueOf = function () { return this.__n; };
    Node.prototype.toString = function () { return "Node(" + this.__n + ")"; };
    Object.defineProperty(Node.prototype, "id", { get: function () { return this.__n; } });
    Object.defineProperty(Node.prototype, "transform", {
        get: function () { return new Transform(this.__n); }
    });
    Object.defineProperty(Node.prototype, "rigidbody", {
        get: function () { return new Rigidbody(this.__n); }
    });
    Object.defineProperty(Node.prototype, "vehicle", {
        get: function () { return new Vehicle(this.__n); }
    });
    Object.defineProperty(Node.prototype, "wheel", {
        get: function () { return new Wheel(this.__n); }
    });
    Object.defineProperty(Node.prototype, "camera", {
        get: function () { return new Camera(this.__n); }
    });
    Object.defineProperty(Node.prototype, "light", {
        get: function () { return new Light(this.__n); }
    });
    Object.defineProperty(Node.prototype, "image", {
        get: function () { return new Image(this.__n); }
    });
    Object.defineProperty(Node.prototype, "position", {
        get: function () { return new V3(this.__n, 0); },
        set: function (v) { this.transform.position = v; }
    });
    Object.defineProperty(Node.prototype, "velocity", {
        get: function () { return body.getVel(this.__n); },
        set: function (v) { body.setVel(this.__n, v[0], v[1], v[2]); }
    });
    // Radians per second about the world's axes.
    Object.defineProperty(Node.prototype, "spin", {
        get: function () { return body.getSpin(this.__n); },
        set: function (v) { body.setSpin(this.__n, v[0], v[1], v[2]); }
    });
    Object.defineProperty(Node.prototype, "grounded", {
        get: function () { return body.grounded(this.__n); }
    });
    Object.defineProperty(Node.prototype, "text", {
        get: function () { return new Text(this.__n); },
        set: function (t) { node.setText(this.__n, "" + t); }
    });
    Object.defineProperty(Node.prototype, "name", {
        get: function () { return sget(this.__n, "node.name"); },
        set: function (v) { sset(this.__n, "node.name", v); }
    });
    Node.prototype.impulse = function (x, y, z) { body.impulse(this.__n, x, y, z); return this; };
    Node.prototype.setVelocity = function (x, y, z) { body.setVel(this.__n, x, y, z); return this; };
    Node.prototype.isValid = function () { return this.__n >= 0; };

    globalThis.Node = Node;
    globalThis.Vec3 = V3;
    globalThis.Transform = Transform;
    globalThis.Rigidbody = Rigidbody;
    globalThis.Camera = Camera;
    globalThis.Light = Light;
    globalThis.Text = Text;
    globalThis.Image = Image;
    // scene.find gives back a Node - and a Node is still a number where one
    // is wanted, so scene.find("X") keeps working in old code too.
    var rawFind = scene.find;
    scene.find = function (name) { return new Node(rawFind(name)); };

    // ---- spawn -----------------------------------------------------------
    // scene.spawn(src, parent, name) copies a subtree an author placed and
    // gives back a Node; scene.destroy() takes one away. Wrapped here for the
    // same reason find() is: everything a behaviour holds should be a Node.
    // A host older than the binding simply does not have it - spawning then
    // answers an invalid Node instead of throwing, exactly as reading an
    // unknown property answers 0.
    var rawSpawn = scene.spawn, rawChildAt = scene.childAt, rawParent = scene.parent;
    if (typeof rawSpawn === "function") {
        scene.spawn = function (src, parent, name) {
            return new Node(rawSpawn(+src, parent === undefined ? 0 : +parent,
                                     name === undefined ? null : "" + name));
        };
        scene.childAt = function (n, i) { return new Node(rawChildAt(+n, i)); };
        scene.parent = function (n) { return new Node(rawParent(+n)); };
        // The children as an array, because every caller was about to write
        // this loop and one of them was going to write it wrong.
        scene.children = function (n) {
            var out = [], c = scene.childCount(+n);
            for (var i = 0; i < c; i++) out.push(new Node(rawChildAt(+n, i)));
            return out;
        };
        Node.prototype.spawn = function (parent, name) {
            return scene.spawn(this.__n, parent === undefined ? 0 : parent, name);
        };
        Node.prototype.destroy = function () { return scene.destroy(this.__n); };
        Node.prototype.children = function () { return scene.children(this.__n); };
    }
    globalThis.__wrapSelf = function (id) { return new Node(id); };

    // The running game. Outside one (the editor's play mode) every call is a
    // no-op that answers 0, so a game script runs there too.
    var call = typeof __game === "function" ? __game : function () { return 0; };
    function id(n) { return n === undefined || n === null ? 0 : +n; }
    globalThis.game = {
        save: function (slot) { call("save", slot || "quick"); },
        load: function (slot) { call("load", slot || "quick"); },
        hasSave: function (slot) { return call("has", slot || "quick") === 1; },
        restart: function () { call("restart"); },
        changeScene: function (path, opts) {
            if (typeof store !== "undefined") store.set("run-spawn", (opts && opts.spawn) || "");
            call("scene", path);
        },
        scene: function () { return typeof store === "undefined" ? null : store.get("run-scene"); },
        spawn: function () { return typeof store === "undefined" ? null : store.get("run-spawn") || null; },
        win: function (reason) { call("win", reason || ""); },
        lose: function (reason) { call("lose", reason || ""); },
        progress: function (value) { call("progress", "", value); },
        // look (first person): {pitch, turn: radians per mouse pixel, eyes: the camera}
        player: function (node, controls, facing, look) {
            call("player", controls || "walk", id(node), facing || 0, look ? look.pitch : 0, look ? look.turn : 0,
                 look ? id(look.eyes) : 0);
        },
        objective: function (node) { call("objective", "", id(node)); },
        freeze: function (ticks) { call("freeze", "", ticks); },
        shake: function (strength, ticks) { call("shake", "", strength, ticks || 12); },
        burst: function (preset, x, y, z) { call("burst", preset, x, y, z); },
        tick: function () { return call("tick"); },
        over: function () { return call("over") === 1; },
        // While paused only paused() of behaviours runs. Answers whether it stands still now.
        pause: function (on) { return call("pause", "", on === false ? 0 : 1) === 1; },
        paused: function () { return call("paused") === 1; },
        // A menu is open while the world moves on: the player gets his mouse pointer.
        inMenu: function (on) { call("inMenu", "", on ? 1 : 0); },
        pauseAsked: function () { return call("pauseAsked") === 1; },
        quit: function () { call("quit"); },
        // The run (inventory, flags, checkpoint) as one value on the disk, and back.
        keep: function (slot) { return call("keep", slot) === 1; },
        kept: function (slot) { return call("kept", slot) === 1; },
        recall: function (slot) { return call("recall", slot) === 1; },
        forget: function () { call("forget"); },
        language: function (code) { call("language", code); },
        volume: function (what, gain) { call("volume", what, gain); },
        textSize: function (scale) { call("textSize", "", scale); },
        reducedMotion: function (on) { call("reducedMotion", "", on ? 1 : 0); },
        fullscreen: function (on) { call("fullscreen", "", on ? 1 : 0); }
    };
})();
)JS"
// Engine globals that are pure JavaScript over __game/__game_list.
#include "script/physics.inl"
#include "script/nav.inl"
#include "script/pad.inl"
#include "script/sea.inl"
// The kit parts, core first.
#include "kit/core.inl"
#include "kit/net.inl"
#include "kit/held.inl"
#include "kit/ui.inl"
#include "kit/motion.inl"
#include "kit/swim.inl"
#include "kit/leak.inl"
#include "kit/camera.inl"
#include "kit/first_person.inl"
#include "kit/creatures.inl"
#include "kit/figure.inl"
#include "kit/tentacle.inl"
#include "kit/melee.inl"
#include "kit/gun.inl"
#include "kit/cruise.inl"
#include "kit/director.inl"
#include "kit/clips.inl"
#include "kit/inventory.inl"
#include "kit/use.inl"
#include "kit/things.inl"
#include "kit/power.inl"
#include "kit/flashlight.inl"
#include "kit/eyes.inl"
#include "kit/parts.inl"
#include "kit/cutscene.inl"
#include "kit/slime.inl"
#include "kit/decals.inl"
#include "kit/vehicle.inl"
#include "kit/ride.inl"
#include "kit/lift.inl"
#include "kit/gangway.inl"
#include "kit/valve.inl"
#include "kit/captions.inl"
#include "kit/tunes.inl"
#include "kit/story.inl"
#include "kit/feel.inl"
#include "kit/settings.inl"
#include "kit/menu.inl"
#include "kit/game_menu.inl"
#include "kit/cad.inl"
;

#endif /* DAI_PRELUDE_H */
