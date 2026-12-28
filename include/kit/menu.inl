/* kit.menuPage, kit.menu: lists to choose from with keys, pad or mouse. Everything is read as
 * input of the run, so a replay can drive them. Part of DAI_JS_PRELUDE. */
R"JS(
(function () {
    var kit = globalThis.kit;
    var LINES = 720;                        // the sizes below are for a picture that high
    var ROW = 46, TEXT = 25, TITLE = 40, LEFT = 90, WIDTH = 560, VALUE = 300, GAP = 26, ARROW = 9;
    var SHADE = 0xB0080A10, BAR = 0x38FFE0A0, PLAIN = 0xFFD8D4C8, CHOSEN = 0xFFFFF2D0, QUIET = 0xFF8C8C90;
    var selected = {}, pointer = null, clicked = true;

    // Every name is asked, also after a hit: kit.pressed remembers what it saw.
    function any(names) { return names.filter(kit.pressed).length > 0; }

    // The mouse belongs to the game, so the pointer is moved here: true when it was.
    function movePointer(size) {
        if (!pointer) pointer = [LEFT * 0.6, size[1] / 2];
        var dx = input.mouseDX(), dy = input.mouseDY();
        pointer = [kit.clamp(pointer[0] + dx, 0, size[0]), kit.clamp(pointer[1] + dy, 0, size[1])];
        return dx !== 0 || dy !== 0;
    }

    function click() {
        var down = input.mouseButton(0), now = down && !clicked;
        clicked = down;
        return now;
    }

    function drawPointer(s) {
        for (var i = 0; i < 7; i++) gui.rect(pointer[0], pointer[1] + i * 2 * s, (i < 5 ? i + 1 : 7 - i) * 2 * s, 2 * s, CHOSEN);
    }

    function drawRow(row, x, y, s, chosen) {
        if (chosen) gui.rect(x - 14 * s, y, WIDTH * s, (ROW - 6) * s, BAR);
        var color = chosen ? CHOSEN : PLAIN;
        gui.text(x, y + 7 * s, row.text, TEXT * s, color);
        if (row.value === undefined) return;
        var text = "<  " + row.value + "  >";
        gui.text(x + VALUE * s, y + 7 * s, text, TEXT * s, color);
    }

    // rows: [{id, text, value}]; one with a value is turned with left and right. Answers null or
    // {id, turn}: turn is -1 or 1, and 0 for a row that was chosen.
    kit.menuPage = function (title, rows, note) {
        var size = gui.size(), s = size[1] / LINES, x = LEFT * s;
        var top = (size[1] - (rows.length * ROW + TITLE + GAP) * s) / 2, first = top + (TITLE + GAP) * s;
        var step = (any(["down", "s"]) ? 1 : 0) - (any(["up", "w"]) ? 1 : 0);
        var turn = (any(["right", "d"]) ? 1 : 0) - (any(["left", "a"]) ? 1 : 0);
        var pick = any(["enter", "space", "e"]);
        var at = ((selected[title] || 0) + step + rows.length) % rows.length;
        var moved = movePointer(size), hit = click();
        var under = Math.floor((pointer[1] - first) / (ROW * s));
        var over = under >= 0 && under < rows.length && pointer[0] < x + WIDTH * s;
        if (over && (moved || hit)) at = under;
        selected[title] = at;

        gui.rect(0, 0, x + (WIDTH + 40) * s, size[1], SHADE);
        gui.text(x, top, title, TITLE * s, CHOSEN);
        for (var i = 0; i < rows.length; i++) drawRow(rows[i], x, first + i * ROW * s, s, i === at);
        if (note) gui.text(x, size[1] - 50 * s, note, TEXT * 0.72 * s, QUIET);
        drawPointer(s);

        var row = rows[at], chosen = pick || (hit && over);
        if (row.value === undefined) return chosen ? { id: row.id, turn: 0 } : null;
        if (hit && over) turn = pointer[0] < x + (VALUE + 2 * ARROW) * s ? -1 : 1;
        else if (chosen) turn = 1;
        return turn ? { id: row.id, turn: turn } : null;
    };

    // The next time this page is drawn its first row is chosen.
    kit.menuTop = function (title) { delete selected[title]; };

    // Draws the list; answers the chosen item on the tick it is chosen, else null.
    kit.menu = function (title, items) {
        var answer = kit.menuPage(title, items.map(function (item) { return { id: item, text: item }; }));
        return answer ? answer.id : null;
    };
})();
)JS"
