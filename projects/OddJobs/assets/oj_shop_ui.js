var OJ_EFFECT = {
  screwdriver: "3x unscrew speed", ratchet: "8x unscrew speed", drill: "20x unscrew speed",
  impact: "60x unscrew speed", drone: "unscrews bolts nearby",
  harness: "climb any girder, 14 m", lift: "ride up to platform 1", jetpack: "fly anywhere, fuel bar"
};

function ojShopState(G, it) {
  if (G.owned[it.id]) return ["OWNED", OJ_COL.good];
  if (G.money >= it.price) return ["BUY", OJ_COL.gold];
  return ["need " + ojMoney(it.price - G.money), OJ_COL.bad];
}

function ojShopLayout(L) {
  var u = L.u, w = Math.min(L.W - 40 * u, 860 * u), h = 500 * u;
  return { u: u, x: (L.W - w) / 2, y: (L.H - h) / 2, w: w, h: h, size: 18 * u, rh: 34 * u, pad: 24 * u };
}

function ojShopRight(S) {
  return S.x + S.w - S.pad;
}

function ojShopHeader(G, S, y, title) {
  OJ_OPS.push(["text", S.x + S.pad, y + 6 * S.u, String(title), 15 * S.u, OJ_COL.dim]);
  OJ_OPS.push(["rect", S.x + S.pad, y + 26 * S.u, S.w - S.pad * 2, Math.max(1, S.u), OJ_COL.line]);
  return y + S.rh;
}

function ojShopRow(G, S, y, n, it) {
  var st = ojShopState(G, it), sel = G.ui.shopSel === n - 1, c = S.x + S.pad;
  if (sel) OJ_OPS.push(["rect", S.x + 8 * S.u, y - 4 * S.u, S.w - 16 * S.u, S.rh - 2 * S.u, OJ_COL.sel]);
  OJ_OPS.push(["text", c, y, String(String(n)), S.size, OJ_COL.gold]);
  OJ_OPS.push(["text", c + 36 * S.u, y, String(it.name), S.size, G.owned[it.id] ? OJ_COL.dim : OJ_COL.text]);
  OJ_OPS.push(["text", c + 250 * S.u, y, String(ojMoney(it.price)), S.size, OJ_COL.text]);
  OJ_OPS.push(["text", c + 360 * S.u, y, String(OJ_EFFECT[it.id] || ""), S.size * 0.9, OJ_COL.dim]);
  OJ_OPS.push(["text", ojShopRight(S) - ojTextW(st[0], S.size), y, String(st[0]), S.size, st[1]]);
}

function ojShopDraw(G) {
  var L = ojUiScale(), S = ojShopLayout(L), u = S.u;
  OJ_OPS.push(["rect", 0, 0, L.W, L.H, OJ_COL.backdrop]);
  ojPanel(S.x, S.y, S.w, S.h, u, true);
  OJ_OPS.push(["text", S.x + S.pad, S.y + 18 * u, "JOB VAN - TOOLS AND GEAR", 28 * u, OJ_COL.gold]);
  var m = "Cash " + ojMoney(G.money);
  OJ_OPS.push(["text", ojShopRight(S) - ojTextW(m, 22 * u), S.y + 22 * u, String(m), 22 * u, OJ_COL.text]);
  var rows = ojShopRows(), y = S.y + 70 * u, n = 0;
  y = ojShopHeader(G, S, y, "TOOLS");
  for (var i = 0; i < rows.length; i++) {
    if (!ojIsTool(rows[i].id) && ojIsTool(rows[Math.max(0, i - 1)].id)) y = ojShopHeader(G, S, y + 6 * u, "GETTING UP");
    n++;
    ojShopRow(G, S, y, n, rows[i]);
    y += S.rh;
  }
  var foot = "1-" + rows.length + ": buy     E or Tab: close";
  ojTextC(S.x + S.w / 2, S.y + S.h - 40 * u, foot, 17 * u, OJ_COL.dim);
}
