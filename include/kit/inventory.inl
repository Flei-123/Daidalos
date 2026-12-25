/* kit.give/has/take/items and kit.flag: what a run has collected and switched.
 * Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var INVENTORY = "run-inventory", FLAGS = "run-flags";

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
})();
)JS"
