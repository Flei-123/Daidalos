/* Every other kit part is compiled when a script first touches one of its names, so a script
 * pays only for what it uses (src/dai_script_kit.cpp). Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var parts = __kitParts();       // per part: the kit names it defines
    var loaded = [];

    function load(part) {
        if (loaded[part]) return;
        loaded[part] = true;
        var overrides = {};         // what a script put there itself outlives the part
        parts[part].forEach(function (name) {
            var slot = Object.getOwnPropertyDescriptor(kit, name);
            if (slot && !slot.get) overrides[name] = slot.value;
            else delete kit[name];
        });
        __kitLoad(part);
        Object.assign(kit, overrides);
    }

    parts.forEach(function (names, part) {
        names.forEach(function (name) {
            Object.defineProperty(kit, name, {
                configurable: true,
                enumerable: true,
                get: function () { load(part); return kit[name]; },
                set: function (value) {
                    Object.defineProperty(kit, name, { configurable: true, enumerable: true, writable: true, value: value });
                }
            });
        });
    });
})();
)JS"
