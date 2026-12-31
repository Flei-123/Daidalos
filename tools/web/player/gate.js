// The gate's side of the page (tools/web/check_player.py, check_drive.py). ?report=<seconds> sends
// the log, frame times, the sound that left the page and a picture after that time.
//   &keys=<KeyboardEvent.code,...>  taps them and holds the last
//   &size=1920x1080                 canvas pixels
//   &args=--headless,900,...        added to the runtime's arguments
//   &post=/dump.wav                 a file of the game to send back
//   &reload=1                       loads the page once more first, to see that saves survive
const query = new URLSearchParams(location.search);
const KEY_TAP_MS = 150;
const KEY_GAP_MS = 2000;
const FRAMES_PER_PROFILE = 60;          // the runtime prints a line starting "PROF max" that often
const LONG_FRAME_MS = 33;
const LEVEL_EVERY_MS = 100;
const RELOADED = "dai-gate-reloaded";
const PROBE = "/saves/gate-probe";      // a file of the gate's own, to see it come back

const seconds = Number(query.get("report"));
const opened = performance.now();
const lines = [];
const profiles = [];
const gaps = [];                        // [time, milliseconds] between two animation frames
const levels = [];
let game = null, keepSaves = null, firstPicture = 0;
let ended = Infinity;                   // the report's own work stalls frames: they are not the game's

const size = query.get("size")?.split("x").map(Number);
if (size) {
    const canvas = document.getElementById("canvas");
    canvas.style.width = size[0] / devicePixelRatio + "px";
    canvas.style.height = size[1] / devicePixelRatio + "px";
}

// whatever is wired to the speakers is also heard by an analyser
const connect = AudioNode.prototype.connect;
AudioNode.prototype.connect = function (target, ...rest) {
    if (target instanceof AudioDestinationNode) {
        const ear = this.context.createAnalyser();
        const samples = new Float32Array(ear.fftSize);
        connect.call(this, ear);
        setInterval(() => {
            ear.getFloatTimeDomainData(samples);
            const rms = Math.sqrt(samples.reduce((sum, v) => sum + v * v, 0) / samples.length);
            levels.push({ rms, state: this.context.state, rate: this.context.sampleRate });
        }, LEVEL_EVERY_MS);
    }
    return connect.call(this, target, ...rest);
};

// what only a real hand can do: fullscreen, a held pointer, keys the browser itself trusts
document.addEventListener("fullscreenchange", () => note("page: fullscreen " + !!document.fullscreenElement));
document.addEventListener("pointerlockchange", () => note("page: pointer held " + !!document.pointerLockElement));
const trusted = new Set();
addEventListener("keydown", event => {
    if (event.isTrusted && !trusted.has(event.code)) note("page: real key " + event.code);
    if (event.isTrusted) trusted.add(event.code);
}, true);

document.addEventListener("pointerlockerror", () => note("page: pointer refused"));
addEventListener("mousedown", event => {
    if (event.isTrusted) note("page: real click on " + event.target.id);
}, true);

export function note(line) {
    lines.push(line);
    if (line.includes("PROF max")) profiles.push(performance.now());
    if (line.startsWith("pipelines:") && !firstPicture) firstPicture = performance.now() - opened;
}

export const extraArguments = () => query.get("args")?.split(",") ?? [];

export function started(module, keep) {
    note(`page: files after ${((performance.now() - opened) / 1000).toFixed(1)} s, ` +
         `${(performance.getEntriesByType("resource").reduce((sum, r) => sum + r.transferSize, 0) / 1048576).toFixed(0)} MB downloaded`);
    game = module;
    keepSaves = keep;
    note("page: saved before: " + saves().join(" "));
}

const saves = () => game.FS.readdir("/saves").filter(name => !name.startsWith("."));

function watchFrames() {
    let last = 0;
    const frame = now => {
        if (last) gaps.push([now, now - last]);
        last = now;
        requestAnimationFrame(frame);
    };
    requestAnimationFrame(frame);
}

// All keys but the last are tapped, the last one is held; spread over the second half.
function play(codes) {
    const send = (type, code) => dispatchEvent(new KeyboardEvent(type, { code, bubbles: true }));
    codes.forEach((code, i) => setTimeout(() => {
        send("keydown", code);
        if (i < codes.length - 1) setTimeout(() => send("keyup", code), KEY_TAP_MS);
    }, seconds * 500 + i * KEY_GAP_MS));
}

// the second half of the run: loading is over by then
function measured() {
    const late = profiles.slice(Math.floor(profiles.length / 2));
    const out = [`page: loaded after ${(firstPicture / 1000).toFixed(1)} s`];
    if (late.length > 1) {
        const rate = (late.length - 1) * FRAMES_PER_PROFILE * 1000 / (late.at(-1) - late[0]);
        const canvas = document.getElementById("canvas");
        out.push(`page: ${rate.toFixed(1)} frames per second at ${canvas.width}x${canvas.height}`);
    }
    const late_gaps = gaps.filter(([at]) => at - opened > seconds * 600 && at <= ended);
    const driven = late_gaps.map(([, ms]) => ms).sort((a, b) => b - a);
    const long = late_gaps.filter(([, ms]) => ms > LONG_FRAME_MS);
    if (long.length)
        out.push("page: long frames at " + long.slice(0, 5).map(([at, ms]) => `${((at - opened) / 1000).toFixed(1)} s (${ms.toFixed(0)} ms)`));
    if (driven.length)
        out.push(`page: ${driven.length} frames, longest ${driven.slice(0, 5).map(ms => ms.toFixed(1))} ms, ` +
                 `${driven.filter(ms => ms > LONG_FRAME_MS).length} over ${LONG_FRAME_MS} ms`);
    if (levels.length) {
        const loud = levels.filter(l => l.rms > 0.001);
        out.push(`page: sound ${levels.at(-1).state} ${levels.at(-1).rate} Hz, ${loud.length}/${levels.length} ` +
                 `windows audible, loudest rms ${Math.max(...levels.map(l => l.rms)).toFixed(3)}`);
    } else out.push("page: sound never connected");
    return out;
}

async function report() {
    const post = (name, body) => fetch("/report/" + name, { method: "POST", body });
    watchFrames();
    play(query.get("keys")?.split(",") ?? []);
    await new Promise(resolve => setTimeout(resolve, seconds * 1000));
    ended = performance.now();
    if (game) {
        game.FS.writeFile(PROBE, "kept");
        await keepSaves();
        note("page: saved after: " + saves().join(" "));
        if (query.has("post")) await post("game_file", game.FS.readFile(query.get("post")));
    }
    if (query.has("reload") && !sessionStorage.getItem(RELOADED)) {
        sessionStorage.setItem(RELOADED, "1");
        await post("first.txt", lines.concat(measured()).join("\n"));
        location.reload();
        return;
    }
    const picture = await new Promise(resolve => document.getElementById("canvas").toBlob(resolve));
    if (picture) await post("player.png", picture);
    await post("player.txt", lines.concat(measured()).join("\n"));
    await post("done.txt", "");
}

report();
