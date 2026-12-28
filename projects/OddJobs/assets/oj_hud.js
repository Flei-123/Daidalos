var OJ_GLYPH = 0.6, OJ_FOV = 70, OJ_RING_R = 34, OJ_AIM_R = 0.2;
function ojArgb(c) {
  return ((c & 0xFF00FF00) | ((c >>> 16) & 0xFF) | ((c & 0xFF) << 16)) >>> 0;
}

var OJ_COL = { panel: ojArgb(0xE6101218), edge: ojArgb(0xFFC8A15A), text: ojArgb(0xFFF2EBDD), dim: ojArgb(0xFFB4AEA4),
               gold: ojArgb(0xFFFFC857), good: ojArgb(0xFF7DDB7D), bad: ojArgb(0xFFFF8A7A), ring: ojArgb(0xFFFFC857),
               track: ojArgb(0x8C101218), fuel: ojArgb(0xFF59C3FF), shade: ojArgb(0xC8101218), line: ojArgb(0x80C8A15A),
               sel: ojArgb(0x60C8A15A), aim: ojArgb(0xFF7DFF9A), ink: ojArgb(0xFF101218), solid: ojArgb(0xFF14171E), backdrop: 0xC0000000, dark: ojArgb(0xC0303438) };

function ojUiScale() {
  var s = typeof ui === "object" ? ui.viewport() : [1280, 720];
  var W = s[0] > 0 ? s[0] : 1280, H = s[1] > 0 ? s[1] : 720;
  return { W: W, H: H, u: Math.min(W / 1280, H / 720) };
}

function ojTextW(str, size) {
  if (typeof ui === "object") return ui.textWidth(String(str), size);
  return String(str).length * OJ_GLYPH * size;
}

function ojMoney(v) {
  var n = Math.round(Math.abs(v)), s = String(n), out = "";
  while (s.length > 3) { out = "," + s.slice(s.length - 3) + out; s = s.slice(0, s.length - 3); }
  return (v < 0 ? "-$" : "$") + s + out;
}

function ojClock(t) {
  var s = Math.max(0, Math.floor(t)), h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), r = s % 60;
  var mm = (m < 10 ? "0" : "") + m, ss = (r < 10 ? "0" : "") + r;
  return h > 0 ? h + ":" + mm + ":" + ss : mm + ":" + ss;
}

function ojPanel(x, y, w, h, u, solid) {
  OJ_OPS.push(["rect", x, y, w, h, solid ? OJ_COL.solid : OJ_COL.panel]);
  OJ_OPS.push(["rect", x, y, w, Math.max(2, 3 * u), OJ_COL.edge]);
}

function ojTextC(cx, y, str, size, col) {
  OJ_OPS.push(["text", cx - ojTextW(str, size) / 2, y, String(str), size, col]);
}

function ojReachName(G) {
  if (G.owned.jetpack) return "Jetpack";
  if (G.owned.lift && G.owned.harness) return "Lift + harness";
  if (G.owned.lift) return "Lift + ladder";
  if (G.owned.harness) return "Climbing harness";
  return "Ladder";
}

function ojHudRows(G) {
  var tool = ojItem(G.tool);
  return [["Money", ojMoney(G.money), OJ_COL.gold],
          ["Tool", tool ? tool.name : G.tool, OJ_COL.text],
          ["Gone", ojF1(ojPct(G)) + " % of the tower gone", OJ_COL.text],
          ["Bolts removed", String(G.boltsRemoved), OJ_COL.text],
          ["Girders down", G.girdersDown + " / " + G.totalGirders, OJ_COL.text],
          ["Time", ojClock(G.t), OJ_COL.text],
          ["Reach", ojReachName(G) + " (" + ojMobilityCap(G) + " m)", OJ_COL.dim]];
}

function ojHudDraw(G) {
  var L = ojUiScale(), u = L.u, size = 18 * u, lh = 27 * u, pad = 14 * u;
  var rows = ojHudRows(G), lw = 0, vw = 0;
  for (var i = 0; i < rows.length; i++) {
    lw = Math.max(lw, ojTextW(rows[i][0], size * 0.85));
    vw = Math.max(vw, ojTextW(rows[i][1], size));
  }
  var x = 16 * u, y = 16 * u, w = pad * 3 + lw + vw, h = pad * 2 + lh * (rows.length - 1) + size * 1.15;
  var fuelH = G.owned.jetpack ? 30 * u : 0;
  ojPanel(x, y, w, h + fuelH, u);
  for (var r = 0; r < rows.length; r++) {
    var ry = y + pad + r * lh;
    OJ_OPS.push(["text", x + pad, ry + size * 0.1, String(rows[r][0]), size * 0.85, OJ_COL.dim]);
    OJ_OPS.push(["text", x + pad * 2 + lw, ry, String(rows[r][1]), size, rows[r][2]]);
  }
  if (G.owned.jetpack) ojFuelDraw(G, x + pad, y + h + 4 * u, w - pad * 2, u);
  ojCrosshair(L);
  ojPromptDraw(G, L);
}

function ojFuelDraw(G, x, y, w, u) {
  var size = 15 * u, bw = w - ojTextW("Fuel", size) - 10 * u, bx = x + w - bw, bh = 12 * u;
  OJ_OPS.push(["text", x, y, "Fuel", size, OJ_COL.dim]);
  OJ_OPS.push(["rect", bx, y + 2 * u, bw, bh, OJ_COL.dark]);
  var f = G.fuelMax > 0 ? Math.max(0, Math.min(1, G.fuel / G.fuelMax)) : 0;
  OJ_OPS.push(["rect", bx, y + 2 * u, bw * f, bh, f > 0.25 ? OJ_COL.fuel : OJ_COL.bad]);
}

function ojCrosshair(L) {
  var cx = L.W / 2, cy = L.H / 2, u = L.u, a = 9 * u, t = Math.max(2, 2 * u);
  OJ_OPS.push(["rect", cx - a, cy - t / 2, a * 2, t, 0xD0FFFFFF]);
  OJ_OPS.push(["rect", cx - t / 2, cy - a, t, a * 2, 0xD0FFFFFF]);
}

function ojProject(G, p, L) {
  var e = ojEye(G), y = G.player.yaw * OJ_DEG, pt = G.player.pitch * OJ_DEG, f = ojForward(G);
  var r = [Math.cos(y), 0, -Math.sin(y)], up = [Math.sin(pt) * Math.sin(y), Math.cos(pt), Math.sin(pt) * Math.cos(y)];
  var d = [p[0] - e[0], p[1] - e[1], p[2] - e[2]];
  var z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
  if (z < 0.05) return null;
  var t = Math.tan(OJ_FOV * OJ_DEG / 2), k = L.H / 2 / (t * z);
  return { x: L.W / 2 + (d[0] * r[0] + d[2] * r[2]) * k,
           y: L.H / 2 - (d[0] * up[0] + d[1] * up[1] + d[2] * up[2]) * k, k: k };
}

function ojAlpha(col, a) {
  return (((Math.round(((col >>> 24) & 0xFF) * a) & 0xFF) << 24) | (col & 0xFFFFFF)) >>> 0;
}

function ojArcCover(dx, dy, R, w, frac) {
  var r = Math.sqrt(dx * dx + dy * dy), c = Math.max(0, Math.min(1, w / 2 + 0.5 - Math.abs(r - R)));
  if (c <= 0 || frac >= 1) return c;
  var a = Math.atan2(dx, -dy);
  if (a < 0) a += Math.PI * 2;
  var end = frac * Math.PI * 2, s = a > end + (Math.PI * 2 - end) / 2 ? a - Math.PI * 2 : a;
  var k = Math.min(s * r + 0.5, (end - a) * r + 0.5);
  return c * Math.max(0, Math.min(1, k));
}

function ojArc(cx, cy, R, w, frac, col) {
  if (!(frac > 0) || !(R > 0)) return;
  var ro = R + w / 2 + 1, ri = Math.max(0, R - w / 2 - 1);
  var y0 = Math.floor(cy - ro), y1 = Math.ceil(cy + ro);
  for (var py = y0; py < y1; py++) {
    var dy = py + 0.5 - cy, ho = ro * ro - dy * dy;
    if (ho <= 0) continue;
    var xo = Math.sqrt(ho), xi = ri * ri - dy * dy > 0 ? Math.sqrt(ri * ri - dy * dy) : -1;
    var x0 = Math.floor(cx - xo), x1 = Math.ceil(cx + xo), runX = 0, runN = 0, runQ = 0;
    for (var px = x0; px <= x1; px++) {
      var dx = px + 0.5 - cx, q = 0;
      if (px <= x1 - 1 && !(xi > 0 && Math.abs(dx) < xi - 0.75)) q = Math.round(ojArcCover(dx, dy, R, w, frac) * 16);
      if (q === runQ && runN > 0 && px <= x1 - 1) { runN++; continue; }
      if (runN > 0 && runQ > 0) OJ_OPS.push(["rect", runX, py, runN, 1, ojAlpha(col, runQ / 16)]);
      runX = px; runN = 1; runQ = q;
    }
  }
}

function ojAimOutlineDraw(G) {
  if (!(G.aim.bolt >= 0) || !G.bolts[G.aim.bolt] || G.ui.shop || G.ui.card || G.aim.progress > 0) return;
  var L = ojUiScale(), u = L.u, s = ojProject(G, G.bolts[G.aim.bolt].p, L);
  if (!s) return;
  var R = Math.max(9 * u, Math.min(60 * u, OJ_AIM_R * s.k)), w = Math.max(1.5, 2 * u);
  ojArc(s.x, s.y, R, w + 2.5, 1, OJ_COL.dark);
  ojArc(s.x, s.y, R, w, 1, OJ_COL.aim);
}

function ojRingDraw(G) {
  if (!(G.aim.progress > 0) || G.ui.shop || G.ui.card) return;
  var L = ojUiScale(), u = L.u, cx = L.W / 2, cy = L.H / 2, R = OJ_RING_R * u, w = Math.max(3, 5 * u);
  var p = Math.max(0, Math.min(1, G.aim.progress));
  ojArc(cx, cy, R, w + 3 * u, 1, OJ_COL.track);
  ojArc(cx, cy, R, w, p, OJ_COL.ring);
  var size = 16 * u, label = "Unscrewing " + Math.floor(p * 100) + " %";
  var tw = ojTextW(label, size);
  OJ_OPS.push(["rect", cx - tw / 2 - 8 * u, cy + R + 12 * u, tw + 16 * u, size + 10 * u, OJ_COL.shade]);
  ojTextC(cx, cy + R + 17 * u, label, size, OJ_COL.gold);
}

function ojPromptText(G) {
  if (G.ui.shop || G.ui.card || G.ui.ending) return "";
  var p = G.player;
  if (p.carrying >= 0) return ojNearTruck(G) ? "E: sell girder" : "E: drop girder (sell it at the scrap truck)";
  if (ojNearVan(G)) return "E: open shop";
  if (ojNearestGround(G, 3.0) >= 0) return "E: pick up girder";
  if (G.aim.bolt >= 0 && G.aim.progress <= 0) return "Hold left mouse: unscrew bolt";
  return "";
}

function ojPromptDraw(G, L) {
  var t = ojPromptText(G);
  if (!t) return;
  var u = L.u, size = 18 * u, tw = ojTextW(t, size), y = L.H / 2 + 92 * u;
  OJ_OPS.push(["rect", L.W / 2 - tw / 2 - 10 * u, y - 6 * u, tw + 20 * u, size + 12 * u, OJ_COL.shade]);
  ojTextC(L.W / 2, y, t, size, OJ_COL.text);
}

function ojHintDraw(G) {
  if (!G.hint.text || G.ui.card) return;
  var L = ojUiScale(), u = L.u, size = 19 * u, tw = ojTextW(G.hint.text, size);
  var y = L.H - 70 * u, col = G.hint.text.indexOf("Can't") === 0 || G.hint.text.indexOf("Too high") === 0 ? OJ_COL.bad : OJ_COL.text;
  OJ_OPS.push(["rect", L.W / 2 - tw / 2 - 14 * u, y - 8 * u, tw + 28 * u, size + 16 * u, OJ_COL.panel]);
  ojTextC(L.W / 2, y, G.hint.text, size, col);
}

var OJ_OPS = [];      // what this frame draws, shown as one UI element

function ojDrawUi(G) {
  if (typeof ui !== "object" || !G || (typeof OJ_SCN === "object" && OJ_SCN.clean)) return;
  OJ_OPS = [];
  if (!G.ui.card && !G.ui.ending && !G.ui.shop) {
    ojHudDraw(G);
    ojAimOutlineDraw(G);
    ojRingDraw(G);
    ojHintDraw(G);
  }
  if (G.ui.shop) ojShopDraw(G);
  if (G.ui.card) ojJobCardDraw(G);
  if (G.ui.ending) ojEndingDraw(G);
  ui.show(ui.draw({ id: "oj-hud", width: "100%", height: "100%", ops: OJ_OPS }));
}
