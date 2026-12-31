/* kit.cad: exact parts in millimetres, Z up, built from sketches (docs/CAD.md).
 * A part is the same recipe `dai cad.build` reads; the kernel behind measure()
 * and save() is native and only in the agent tool (src/cad). Part of
 * DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;

    function run(recipe, set, files) {
        if (typeof __cad !== "function")
            throw new Error("kit.cad needs the CAD kernel: run this script with dai cad.build");
        return JSON.parse(__cad(JSON.stringify(recipe), JSON.stringify(set || {}), JSON.stringify(files)));
    }

    function Part(recipe) { this.recipe = recipe; }
    Part.prototype.add = function (type, spec) {
        this.recipe.features.push(Object.assign({ type: type }, spec));
        return this;
    };
    ["extrude", "revolve", "sweep", "hole"].forEach(function (type) {
        Part.prototype[type] = function (spec) { return this.add(type, spec); };
    });
    // Another part as a tool: { mode: "cut" | "add" | "intersect", move, rotate }.
    Part.prototype.body = function (other, spec) {
        return this.add("body", Object.assign({ features: other.recipe.features }, spec));
    };
    // Volume, area, mass, box ...; `set` replaces parameters for this build only.
    Part.prototype.measure = function (set) { return run(this.recipe, set, []); };
    // "x.step", "x.stl", "x.glb" or a list of them, relative to the output folder.
    Part.prototype.save = function (files, set) { return run(this.recipe, set, [].concat(files)); };

    function shape(type, fields, more) { return Object.assign({ type: type }, fields, more); }
    kit.cad = {
        // options: { params, material | density, tolerance }
        part: function (name, options) {
            return new Part(Object.assign({ name: name, params: {}, features: [] }, options));
        },
        rect: function (x, y, w, h, more) { return shape("rect", { at: [x, y], size: [w, h] }, more); },
        circle: function (x, y, d, more) { return shape("circle", { at: [x, y], d: d }, more); },
        ngon: function (x, y, sides, acrossFlats, more) {
            return shape("ngon", { at: [x, y], sides: sides, across_flats: acrossFlats }, more);
        },
        slot: function (x1, y1, x2, y2, d, more) { return shape("slot", { from: [x1, y1], to: [x2, y2], d: d }, more); },
        polygon: function (points, more) { return shape("polygon", { points: points }, more); }
    };
})();
)JS"
