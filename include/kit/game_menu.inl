/* kit.gameMenu: title, pause and settings of a whole game. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var WORDS = {
        en: { go: "Continue", start: "New game", settings: "Settings", quit: "Quit", resume: "Resume",
              retry: "Back to the last checkpoint", leave: "Back to the title", back: "Back", language: "Language",
              quality: "Picture", bounce: "Bounced light", brightness: "Brightness", fullscreen: "Full screen",
              volume: "Volume", music: "Music", mouse: "Looking speed", low: "low", medium: "medium", high: "high",
              ultra: "ultra", auto: "automatic", off: "off", on: "on", paused: "Paused" },
        de: { go: "Weiterspielen", start: "Neues Spiel", settings: "Einstellungen", quit: "Beenden", resume: "Weiter",
              retry: "Zurück zum letzten Speicherpunkt", leave: "Zum Titelbild", back: "Zurück", language: "Sprache",
              quality: "Grafik", bounce: "Abprallendes Licht", brightness: "Helligkeit", fullscreen: "Vollbild",
              volume: "Lautstärke", music: "Musik", mouse: "Mausgeschwindigkeit", low: "niedrig", medium: "mittel",
              high: "hoch", ultra: "ultra", auto: "automatisch", off: "aus", on: "an", paused: "Pause" }
    };
    // What a row steps through: a list of values, or numbers from, to, step and shown as percent.
    var STEPS = {
        quality: ["low", "medium", "high", "ultra"], bounce: ["auto", "off", "medium", "high"], fullscreen: [false, true],
        brightness: { from: -0.4, to: 1, step: 0.1, zero: 0.5 }, volume: { from: 0, to: 1, step: 0.1 },
        music: { from: 0, to: 1, step: 0.1 }, mouse: { from: 0.2, to: 3, step: 0.1 }
    };
    var ROWS = ["language", "quality", "bounce", "brightness", "fullscreen", "volume", "music", "mouse"];
    var BEGUN = "run-begun";          // set once the player is past the title
    var page = "", ready = false, kept = "", waited = 0;

    function words() { return WORDS[kit.setting("language", "en")] || WORDS.en; }

    function shown(name, o) {
        var value = kit.setting(name), w = words(), steps = STEPS[name];
        if (name === "language") return (o.languages.filter(function (l) { return l[0] === value; })[0] || o.languages[0])[1];
        if (steps.step) return Math.round((value + (steps.zero || 0)) * 100) + " %";
        return typeof value === "boolean" ? (value ? w.on : w.off) : w[value];
    }

    function turned(name, by, o) {
        var value = kit.setting(name), steps = STEPS[name];
        if (steps && steps.step) return kit.clamp(Math.round((value + by * steps.step) * 10) / 10, steps.from, steps.to);
        var list = name === "language" ? o.languages.map(function (l) { return l[0]; }) : steps;
        return list[(Math.max(0, list.indexOf(value)) + by + list.length) % list.length];
    }

    function settings(o) {
        var w = words();
        var rows = ROWS.filter(function (name) { return name !== "language" || o.languages.length > 1; })
                       .map(function (name) { return { id: name, text: w[name], value: shown(name, o) }; });
        var answer = kit.menuPage(w.settings, rows.concat([{ id: "back", text: w.back }]));
        if (kit.pressed("escape") || (answer && answer.id === "back")) { page = "menu"; return; }
        if (answer) kit.choose(answer.id, turned(answer.id, answer.turn, o));
    }

    // Where the run stands, written down whenever something worth keeping happened.
    function autosave(o) {
        if (!o.slot || (waited += state.dt) < 1) return;
        waited = 0;
        var now = JSON.stringify([game.scene(), kit.shared("run-checkpoint", 0), kit.items()]);
        if (now === kept) return;
        kept = now;
        game.keep(o.slot);
    }

    function close() { page = ""; game.pause(false); }

    function hasSave(o) { return !!o.slot && typeof store !== "undefined" && store.get(o.slot) !== null; }

    // The world behind the title has not been touched yet: without a save there is nothing to reload.
    function begin(o) {
        var fresh = !hasSave(o) && game.scene() === o.start;
        game.forget();
        kit.loadSettings(o.defaults);      // they were in the run too
        kit.share(BEGUN, true);
        if (fresh) return close();
        page = "";
        game.changeScene(o.start);
    }

    function act(id, o) {
        if (id === "settings") page = "settings";
        if (id === "quit") game.quit();
        if (id === "resume") close();
        if (id === "start") begin(o);
        if (id === "go" && game.recall(o.slot)) { page = ""; kit.retry(); }
        if (id === "retry") { close(); kit.retry(); }
        if (id === "leave") {
            game.keep(o.slot);
            game.forget();
            game.changeScene(o.start);
        }
    }

    function list(ids) {
        var w = words();
        return ids.map(function (id) { return { id: id, text: w[id] }; });
    }

    function title(o) {
        var ids = (hasSave(o) ? ["go"] : []).concat(["start", "settings", "quit"]);
        var answer = kit.menuPage(o.title, list(ids), o.note);
        if (answer) act(answer.id, o);
    }

    function pause(o) {
        var ids = ["resume", "retry", "settings"].concat(o.start ? ["leave"] : [], ["quit"]);
        var answer = kit.menuPage(words().paused, list(ids), o.note);
        if (kit.pressed("escape")) return close();
        if (answer) act(answer.id, o);
    }

    // Call it in frame() and in paused() of one node of every scene. A new run of a game with a `start` scene
    // stands still behind its title; later escape opens the pause. True while a menu is open.
    kit.gameMenu = function (opts) {
        var o = kit.options(opts, { title: "", note: "", slot: "", start: "", languages: [], defaults: {} });
        if (!ready) { ready = true; kit.loadSettings(o.defaults); }
        if (page === "settings") { settings(o); return true; }
        if (o.start && !kit.shared(BEGUN, false)) {
            if (game.pause()) { page = "menu"; title(o); return true; }
            kit.share(BEGUN, true);     // whoever plays by ticks, and a replay, has no title to wait at
        }
        if (game.paused()) { pause(o); return true; }
        page = "";
        if ((kit.pressed("escape") || game.pauseAsked()) && game.pause()) {
            page = "menu";
            kit.menuTop(words().paused);
        }
        else autosave(o);
        return page !== "";
    };
})();
)JS"
