// What the run sounds like: one bed of the scene, small accents now and then, and which
// music plays how tense. It only reads the run and makes no noise a creature could hear.
// `scene-parade` is the state of the other one: off, patrol, investigate, chase, search,
// giveup or wait.
var SCENES = {
    "scenes/park.daidalos": { bed: "bed_valley", calm: "park", accents: [
        { play: "gust", every: [9, 22] }, { play: "creak_wood", every: [14, 34] },
        { play: "creak_metal", every: [17, 45] }, { play: "snow_slide", every: [45, 90] }] },
    "scenes/lake.daidalos": { bed: "bed_valley", calm: "park", accents: [
        { play: "gust", every: [9, 20] }, { play: "creak_wood", every: [20, 45] },
        { play: "snow_slide", every: [50, 95] }, { play: "lapping", every: [3, 6], near: "JettyHead" }] },
    "scenes/theatre.daidalos": { bed: "bed_theatre", accents: [
        { play: "settle", every: [9, 26] }, { play: "pipe_tick", every: [7, 20] }] },
    "scenes/station.daidalos": { bed: "bed_station", accents: [
        { play: "drip", every: [2, 7] }, { play: "pipe_tick", every: [13, 34] }] }
};
var LIT = "run-lit-StreetLights0";          // lamps.js: the first street lights
var CAUGHT = "run-caught";                  // parade.js, heard in the scene that begins again
var NEAR = 14, IN_EARSHOT = 30;             // metres to a hunter that only walks
var HOLD = 6;                               // s before the music calms down or ends
var FADE = 4;                               // s
var REACH = 30;                             // m at which an accent with a place is inaudible
var ENDS = { "true": "cue_close", "false": "cue_open" };    // by the flag `whistle returned`
var here, due = [], music = "", level = 0, held = 0, state_before = "off", ended = false;
var mixes = { chase: false, pause: false };     // the bank's mix states, see soundscape/ambience.py

function init() {
    here = SCENES[game.scene()];
    due = here.accents.map(function (accent, i) { return pause(accent, i); });
    // the store outlives a scene: what hunted in the last one must not score this one
    kit.share("scene-parade", "off");
    audio.play(here.bed);
    if (kit.shared(CAUGHT, false)) audio.play("sting_caught");
    kit.share(CAUGHT, false);
}

// Varies like chance, yet the same run sounds the same again.
function chance(salt) {
    var x = Math.sin(game.tick() * 12.9898 + salt * 78.233) * 43758.5453;
    return x - Math.floor(x);
}

function pause(accent, salt) { return accent.every[0] + chance(salt) * (accent.every[1] - accent.every[0]); }

function loudness(accent) {
    if (!accent.near) return 1;
    var distance = kit.distance(scene.find(accent.near), scene.find("Player"));
    return kit.clamp(1 - distance / REACH, 0, 1);
}

function sprinkle() {
    here.accents.forEach(function (accent, i) {
        if ((due[i] -= state.dt) > 0) return;
        due[i] = pause(accent, i);
        var volume = loudness(accent);
        if (volume > 0) audio.play(accent.play, volume);
    });
}

// [set, intensity] the run asks for now; "" is silence, which the music needs too.
function wanted(hunter) {
    if (hunter === "chase") return ["hunted", 0.85];
    if (hunter === "search" || hunter === "investigate") return ["hunted", 0.55];
    if (hunter === "patrol" || hunter === "giveup") {
        var distance = kit.distance(scene.find("Parade"), scene.find("Player"));
        if (distance < NEAR) return ["hunted", 0.45];
        return distance < IN_EARSHOT ? ["hunted", 0.1] : ["", 0];
    }
    if (hunter === "wait" || !here.calm) return ["", 0];
    return [here.calm, kit.shared(LIT, false) ? 0.7 : 0.1];
}

// Rises at once, calms only after it has stayed calm for a while.
function follow(set, intensity) {
    if (set === music && intensity >= level) held = 0;
    else if (set === "hunted" && music !== "hunted") held = HOLD;
    else if ((held += state.dt) < HOLD) return;
    if (set !== music) {
        held = 0;
        if (set) audio.music(set, intensity);
        else audio.musicStop(FADE);
    } else if (intensity !== level) audio.intensity(intensity);
    music = set;
    level = intensity;
}

function mix(name, on) {
    if (mixes[name] === on) return;
    mixes[name] = on;
    audio.state(name, on);
}

function paused() { mix("pause", true); }

function finish() {
    if (ended) return;
    ended = true;
    audio.musicStop(FADE);
    audio.play(ENDS[String(!!kit.flag("whistle returned"))]);
}

function frame() {
    mix("pause", false);
    mix("chase", kit.shared("scene-parade", "off") === "chase");
    sprinkle();
    if (kit.flag("whistle given")) return finish();
    var hunter = kit.shared("scene-parade", "off");
    var want = wanted(hunter);
    follow(want[0], want[1]);
    // the stinger needs the set it belongs to, which follow() has just started
    if (hunter === "chase" && state_before !== "chase") audio.stinger("seen");
    state_before = hunter;
}
