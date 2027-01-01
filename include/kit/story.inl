/* kit.goal, kit.checkpoint, kit.retry: the thread through a chapter. Part of
 * DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var CHECKPOINT = "run-checkpoint";

    // The one thing to do now: words at the top of the screen, and where the playtest bot
    // heads for. Call every frame.
    kit.goal = function (target, text) {
        if (target !== null && +target > 0) game.objective(target, text || "");
        if (!text) return;
        ui.show(ui.column({ id: "goal", class: "plate", anchor: "top", y: 32 }, [ui.text({ text: text, class: "goal" })]));
    };

    // An empty node the player passes: kit.retry comes back to it. True on that tick.
    kit.checkpoint = function (n, player, radius) {
        var name = node.getStr(+n, "node.name"), last = kit.shared(CHECKPOINT, null);
        if (last && last.scene === game.scene() && last.spawn === name) return false;
        if (kit.distance(n, player) > (radius || 2) || kit.keep(n)) return false;
        kit.keep(n, true);
        kit.share(CHECKPOINT, { scene: game.scene(), spawn: name });
        return true;
    };

    // Caught: the scene begins again at its last checkpoint or where it was entered. What was found, opened and
    // learnt stays (kit.keep), creatures are back where they started.
    kit.retry = function () {
        var last = kit.shared(CHECKPOINT, null), here = game.scene();
        // A checkpoint of the scene before does not count: the way back may be shut.
        var spawn = last && last.scene === here ? last.spawn : game.spawn();
        game.changeScene(here, spawn ? { spawn: spawn } : {});
    };
})();
)JS"
