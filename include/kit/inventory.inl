/* kit.give/has/take/items, kit.flag and kit.keep: what a run has collected,
 * switched and changed. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var INVENTORY = "run-inventory", FLAGS = "run-flags", THINGS = "run-things";

    kit.items = function () { return kit.shared(INVENTORY, []); };
    kit.has = function (item) { return kit.items().indexOf(item) >= 0; };
    kit.give = function (item) {
        var items = kit.items();
        if (items.indexOf(item) < 0) kit.share(INVENTORY, items.concat([item]));
    };
    kit.take = function (item) {
        var items = kit.items(), at = items.indexOf(item);
        if (at < 0) return false;
        items.splice(at, 1);
        kit.share(INVENTORY, items);
        return true;
    };

    // flag(name) reads, flag(name, value) writes.
    kit.flag = function (name, value) {
        var flags = kit.shared(FLAGS, {});
        if (value === undefined) return flags[name] || false;
        flags[name] = value;
        kit.share(FLAGS, flags);
        return value;
    };

    // What a thing looked like, for the next visit to its scene: a scene is
    // loaded fresh every time. Things are told apart by scene and node name.
    kit.keep = function (n, value) {
        var things = kit.shared(THINGS, {}), key = game.scene() + "/" + node.getStr(+n, "node.name");
        if (value === undefined) return things[key];
        things[key] = value;
        kit.share(THINGS, things);
        return value;
    };
})();
)JS"
