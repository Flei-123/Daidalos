/* kit.gameMenu: title, pause and settings of a whole game. Its words are the keys "ui.*"
 * (src/loc/words, a project's tables win). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;

    function choice(values, words) {
        return { options: values, display: words ? function (v) { return "@ui." + v; } : null };
    }
    function percent(min, max, step, zero) {
        return { min: min, max: max, step: step,
                 display: function (v) { return Math.round((v + (zero || 0)) * 100) + " %"; } };
    }
    function onOff() { return { display: function (v) { return v ? "@ui.on" : "@ui.off"; } }; }

    // The settings page: one entry per row. A new setting is one line here, its default in
    // settings.inl and its words "ui.<name>".
    var SETTINGS = {
        language: {},       // filled from opts.languages
        quality: choice(["low", "medium", "high", "ultra"], true),
        resolution: { options: ["auto", "full", "85", "75", "67", "50"],
                      display: function (v) { return isNaN(v) ? "@ui." + v : v + " %"; } },
        bounce: choice(["auto", "off", "medium", "high"], true),
        brightness: percent(-0.4, 1, 0.1, 0.5),
        fullscreen: onOff(),
        volume: percent(0, 1, 0.1),
        music: percent(0, 1, 0.1),
        mouse: percent(0.2, 3, 0.1),
        textSize: percent(0.8, 1.6, 0.1),
        captionSize: percent(0.8, 1.8, 0.2),
        captionBackground: onOff(),
        reducedMotion: onOff()
    };
    var BEGUN = "run-begun";          // set once the player is past the title
    var page = "", ready = false, kept = "", waited = 0, live = null;

    function row(name, o) {
        var entry = SETTINGS[name], value = kit.setting(name);
        var out = { id: name, text: "@ui." + name, value: value, options: entry.options,
                    min: entry.min, max: entry.max, step: entry.step };
        if (entry.display) out.display = entry.display(value);
        if (name === "language") {
            var found = o.languages.filter(function (l) { return l[0] === value; })[0] || o.languages[0];
            out.options = o.languages.map(function (l) { return l[0]; });
            out.value = found[0];
            out.display = found[1];
        }
        return out;
    }

    function settings(o) {
        var rows = Object.keys(SETTINGS)
            .filter(function (name) { return name !== "language" || o.languages.length > 1; })
            .map(function (name) { return row(name, o); });
        var answer = kit.menuPage("menu-settings", "@ui.settings", rows.concat([{ id: "back", text: "@ui.back" }]));
        if (!answer) return;
        if (answer.action === "cancel" || answer.id === "back") page = "menu";
        else if (answer.action === "change") kit.choose(answer.id, answer.value);
    }

    // Where the run stands, written down whenever something worth keeping happened.
    function autosave(o) {
        if (!o.slot || (waited += state.dt) < 1) return;
        waited = 0;
        var now = JSON.stringify([game.scene(), kit.shared("run-checkpoint", 0), kit.shared("run-flags", 0), kit.items()]);
        if (now === kept) return;
        kept = now;
        game.keep(o.slot);
    }

    function close() { page = ""; game.pause(false); }

    function hasSave(o) { return !!o.slot && game.kept(o.slot); }

    // Always loads the scene anew, also the one behind the title: forget() empties what its behaviours
    // have announced, and they remember having announced it.
    function begin(o) {
        game.forget();
        kit.loadSettings(o.defaults);      // they were in the run too
        kit.share(BEGUN, true);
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
            game.changeScene(o.titleScene || o.start);
        }
    }

    function list(ids) {
        return ids.map(function (id) { return { id: id, text: "@ui." + id }; });
    }

    function title(o) {
        var ids = (hasSave(o) ? ["go"] : []).concat(["start", "settings", "quit"]);
        var answer = kit.menuPage("menu-title", o.title, list(ids), o.note);
        if (answer && answer.action === "click") act(answer.id, o);
    }

    function pause(o) {
        var ids = ["resume", "retry", "settings"].concat(o.start ? ["leave"] : [], ["quit"]);
        var answer = kit.menuPage("menu-pause", "@ui.paused", list(ids), o.note);
        if (answer && answer.action === "cancel") return close();
        if (answer) act(answer.id, o);
    }

    // The title over a scene of its own, which goes on moving behind it.
    function liveTitle(o) {
        var here = !!o.titleScene && game.scene() === o.titleScene;
        if (here !== live) game.inMenu(live = here);
        if (here && page !== "settings") title(o);
        return here;
    }

    // Call it in frame() and in paused() of one node of every scene. A new run of a game with a `start` scene
    // stands still behind its title; later escape opens the pause. True while a menu is open.
    kit.gameMenu = function (opts) {
        var o = kit.options(opts, { title: "", note: "", slot: "", start: "", titleScene: "", languages: [], defaults: {} });
        // asked every time, or a key still held after the menu closes would read as a new press
        var escape = kit.pressed("escape");
        if (!ready) { ready = true; kit.loadSettings(o.defaults); }
        var atTitle = liveTitle(o);
        if (page === "settings") { settings(o); return true; }
        if (atTitle) return true;
        if (o.start && !kit.shared(BEGUN, false)) {
            if (game.pause()) { page = "menu"; title(o); return true; }
            kit.share(BEGUN, true);     // whoever plays by ticks, and a replay, has no title to wait at
        }
        if (game.paused()) { pause(o); return true; }
        page = "";
        if ((escape || game.pauseAsked()) && game.pause()) {
            page = "menu";
            ui.forget("menu-pause");        // a new pause begins at its first row
        }
        else autosave(o);
        return page !== "";
    };
})();
)JS"
