// The page of an exported game (dai export target=web): checks the browser, fetches the game,
// keeps its saves in the browser and runs it. ?report=<seconds> is the gate's mode (gate.js).
import { fetchGame } from "./game_files.js";
import { missingRequirements } from "./requirements.js";
import { text } from "./i18n/texts.js";

const SAVES = "/saves";
const TEXTURES = "/textures";
const SAVE_EVERY_MS = 5000;
const BYTES_PER_MB = 1024 * 1024;

const canvas = document.getElementById("canvas");
const status = document.getElementById("status");
const fullscreen = document.getElementById("fullscreen");

fullscreen.textContent = text.fullscreen;
fullscreen.addEventListener("click", () => {
    document.documentElement.requestFullscreen().catch(error => console.warn(error));
    canvas.focus();
});
const hideButton = () => fullscreen.hidden = !!(document.fullscreenElement || document.pointerLockElement);
document.addEventListener("fullscreenchange", hideButton);
document.addEventListener("pointerlockchange", hideButton);

const gate = new URLSearchParams(location.search).has("report") ? await import("./gate.js") : null;

const sync = (module, load) => new Promise((done, failed) =>
    module.FS.syncfs(load, error => error ? failed(error) : done()));

function print(line) {
    gate?.note(line);
    console.log(line);
}

function show(message) {
    status.textContent = message;
    status.hidden = !message;
}

async function boot() {
    const missing = await missingRequirements();
    if (missing.length) {
        show(text.needs + "\n\n" + missing.join("\n"));
        print("page: missing: " + missing.join(", "));
        return;
    }
    let bytes = 0;
    const progress = more => show(text.loading + " " + ((bytes += more) / BYTES_PER_MB).toFixed(0) + " MB");
    progress(0);
    const environment = m => {
        m.ENV.DAI_FONT = "/font.ttf";
        m.ENV.DAI_TEXTURE_CACHE = TEXTURES;
        if (gate) m.ENV.DAI_PROFILE = "1";
    };
    // the engine comes up while the game is still on its way
    const [game, module, font] = await Promise.all([
        fetchGame(progress),
        import("./runtime_main.js").then(({ default: create }) =>
            create({ canvas, print, printErr: print, preRun: [environment] })),
        fetch("font.ttf").then(async response => new Uint8Array(await response.arrayBuffer())),
    ]);
    module.FS.writeFile("/font.ttf", font);
    module.FS.writeFile("/game.dpk", game.archive);
    module.FS.mkdir(TEXTURES);
    for (const [name, data] of game.textures) module.FS.writeFile(TEXTURES + "/" + name, data);
    module.FS.mkdir(SAVES);
    module.FS.mount(module.FS.filesystems.IDBFS, {}, SAVES);
    await sync(module, true);
    const keep = () => sync(module, false).catch(error => print("saves not kept: " + error));
    setInterval(keep, SAVE_EVERY_MS);
    addEventListener("pagehide", keep);
    show("");
    canvas.focus();
    gate?.started(module, keep);
    await module.callMain(["/game.dpk", "--save-dir", SAVES, ...(gate?.extraArguments() ?? [])]);
}

boot().catch(error => {
    // exit() inside main arrives as an exception that carries the status
    if (error?.name === "ExitStatus") return print("exit " + error.status);
    print("page: " + (error?.stack ?? error));
    show(text.failed + ": " + (error.message ?? error));
});
