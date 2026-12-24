/* kit.menu and kit.gameMenu: keyboard menus, so a replay can drive them. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var selected = {};
    var WIDTH = 360, ROW = 44, TEXT = 24;

    function draw(title, items, at) {
        var screen = gui.size(), x = (screen[0] - WIDTH) / 2;
        var height = ROW * (items.length + 1) + 16, y = (screen[1] - height) / 2;
        gui.rect(x, y, WIDTH, height, 0xC0101010);
        gui.text(x + 20, y + 12, title, TEXT + 4);
        for (var i = 0; i < items.length; i++) {
            var row = y + ROW * (i + 1) + 8;
            if (i === at) gui.rect(x + 8, row, WIDTH - 16, ROW - 6, 0x60FFFFFF);
            gui.text(x + 24, row + 7, items[i], TEXT);
        }
    }

    // Draws the menu; returns the chosen item on the tick it is chosen, else null.
    kit.menu = function (title, items) {
        var up = kit.pressed("up"), w = kit.pressed("w"), down = kit.pressed("down"), s = kit.pressed("s");
        var enter = kit.pressed("enter"), space = kit.pressed("space");
        var at = (selected[title] || 0) % items.length;
        if (up || w) at = (at + items.length - 1) % items.length;
        if (down || s) at = (at + 1) % items.length;
        selected[title] = at;
        draw(title, items, at);
        return enter || space ? items[at] : null;
    };

    var open = false;
    // Escape opens it. True while open: skip your controls then. The world
    // keeps running underneath.
    kit.gameMenu = function (slot) {
        if (kit.pressed("escape")) open = !open;
        if (!open) return false;
        var items = game.hasSave(slot) ? ["Resume", "Save", "Load", "Restart"]
                                       : ["Resume", "Save", "Restart"];
        var choice = kit.menu("Menu", items);
        if (choice === null) return true;
        open = false;
        if (choice === "Save") game.save(slot);
        if (choice === "Load") game.load(slot);
        if (choice === "Restart") game.restart();
        return false;
    };
})();
)JS"
