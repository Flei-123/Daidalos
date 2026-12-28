/* kit.menuPage, kit.menu: a page of rows to choose from, built on ui.show, so keys, pad,
 * mouse, ui.click and replays all work. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;

    // A row is {id, text}, plus one of: options + value (+ display), min/max + value (+ display),
    // or a boolean value. Kinds are picked from what the row has.
    function element(row, first) {
        var props = { id: row.id, text: row.text, class: "menu-row", autofocus: first };
        if (row.options) {
            props.options = row.options; props.value = row.value; props.display = row.display;
            return ui.choice(props);
        }
        if (row.max !== undefined) {
            props.min = row.min; props.max = row.max; props.step = row.step;
            props.value = row.value; props.display = row.display;
            return ui.slider(props);
        }
        if (typeof row.value === "boolean") {
            props.value = row.value; props.display = row.display;
            return ui.toggle(props);
        }
        return ui.button(props);
    }

    // Declares the page `id` for this frame and answers what was done on it: null, or
    // {id, action, value}; action "cancel" (escape, pad B) carries the page's id.
    kit.menuPage = function (id, title, rows, note) {
        var list = rows.map(function (row, i) { return element(row, i === 0); });
        var done = ui.show(ui.box({ id: id, class: "menu", modal: true, layer: 10 }, [
            ui.column({ class: "menu-panel" }, [
                title ? ui.text({ text: title, class: "h1" }) : null,
                ui.scroll({ id: id + ".rows", class: "menu-list" }, list),
                note ? ui.text({ text: note, class: "muted" }) : null
            ])
        ]));
        return done.length ? done[0] : null;
    };

    // The list `items`; answers the chosen one on the tick it is chosen, else null.
    kit.menu = function (title, items) {
        var answer = kit.menuPage("kit.menu:" + title, title,
                                  items.map(function (item) { return { id: item, text: item }; }));
        return answer && answer.action === "click" ? answer.id : null;
    };
})();
)JS"
