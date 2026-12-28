/* ui.column, ui.button, ..., ui.show: the tree builders of the UI (docs/UI.md). Plain data
 * only, the engine does the rest. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    if (typeof ui === "undefined") return;      // a script without a UI host
    function element(type, props, children) {
        var node = { type: type };
        for (var name in props) if (props[name] !== undefined) node[name] = props[name];
        if (children !== undefined) node.children = children;
        return node;
    }
    ["column", "row", "box", "scroll"].forEach(function (type) {
        ui[type] = function (props, children) { return element(type, props, children || []); };
    });
    ["text", "button", "slider", "toggle", "choice", "image", "draw", "spacer", "progress"].forEach(function (type) {
        ui[type] = function (props) { return element(type, props); };
    });

    // What a player did on one tree since it was last shown.
    function answers(list) {
        list.get = function (id) {
            for (var i = list.length - 1; i >= 0; i--) if (list[i].id === id) return list[i];
            return null;
        };
        list.clicked = function (id) { var a = list.get(id); return !!a && a.action === "click"; };
        // The new value of a slider, toggle or choice, else what it was.
        list.value = function (id, now) { var a = list.get(id); return a && a.action === "change" ? a.value : now; };
        list.cancelled = list.some(function (a) { return a.action === "cancel"; });
        return list;
    }

    // Call every frame the tree should be there; opts.screen: the name of a screen in the scene.
    ui.show = function (tree, opts) { return answers(ui.__declare(tree, (opts && opts.screen) || "")); };
})();
)JS"
