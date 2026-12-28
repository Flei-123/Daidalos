// A made up desktop on a screen in the scene: windows that open, move and close by the clock.
const SCREEN = "Monitor";
const CYCLE = 8;            // seconds until the story starts again

// 0 before `from`, 1 after `from + seconds`, eased in between
function ramp(t, from, seconds) {
    const k = Math.min(1, Math.max(0, (t - from) / seconds));
    return k * k * (3 - 2 * k);
}

function window_(id, title, x, y, children) {
    return ui.column({ id: id, class: "window", anchor: "top-left", x: x, y: y },
        [ui.text({ text: title, class: "window-title" })].concat(children));
}

function mail(t) {
    ui.show(window_("mail", "Mail", 80, 70, [
        ui.text({ text: "Tickets for Saturday", class: "ink" }),
        ui.text({ text: "Your two tickets are attached.", class: "muted" }),
        ui.button({ id: "open", text: "Open", class: "chip", selected: t > 2.4 }),
    ]), { screen: SCREEN });
}

function download(t) {
    ui.show(window_("download", "Download", 180 + 460 * ramp(t, 3, 1.2), 300, [
        ui.text({ text: "tickets.pdf", class: "ink" }),
        ui.progress({ id: "bytes", value: ramp(t, 3.2, 3), min: 0, max: 1, width: 420 }),
    ]), { screen: SCREEN });
}

function frame() {
    const t = (game.tick() * state.dt) % CYCLE;
    mail(t);
    if (t > 2.8 && t < 7) download(t);      // closing is just not declaring it: it fades out
}
