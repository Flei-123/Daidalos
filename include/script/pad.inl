/* input.pad(): the analog half of the gamepad; its buttons are keys ("pad-a").
 * Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var list = typeof __game_list === "function" ? __game_list : function () { return null; };
    if (typeof input === "undefined") return;
    input.pad = function () {
        var v = list("pad") || [0, 0, 0, 0, 0, 0, 0];
        return { connected: v[0] === 1, lx: v[1], ly: v[2], rx: v[3], ry: v[4], lt: v[5], rt: v[6] };
    };
})();
)JS"
