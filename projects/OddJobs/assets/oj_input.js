var ojKeyPrev = {};

function ojEdge(name, down) {
  var hit = down && !ojKeyPrev[name];
  ojKeyPrev[name] = down;
  return hit;
}

function ojKey(k) {
  return typeof input === "object" && input && input.key(k) ? true : false;
}

function ojEmptyIntent() {
  return { fwd: 0, strafe: 0, dyaw: 0, dpitch: 0, use: false, interact: false,
           up: false, down: false, shop: false, confirm: false, buy: "" };
}

function ojHumanIntent(G) {
  var it = ojEmptyIntent();
  if (typeof input !== "object" || !input) return it;
  if (ojKey("w")) it.fwd += 1;
  if (ojKey("s")) it.fwd -= 1;
  if (ojKey("d")) it.strafe += 1;
  if (ojKey("a")) it.strafe -= 1;
  var sens = typeof mouseSens === "number" ? mouseSens : 0.15;
  it.dyaw = -input.mouseDX() * sens;
  it.dpitch = -input.mouseDY() * sens;
  it.use = input.mouseButton(0) ? true : false;
  it.up = ojKey("space");
  it.down = ojKey("ctrl") || ojKey("c");
  it.interact = ojEdge("e", ojKey("e"));
  it.confirm = ojEdge("enter", ojKey("enter"));
  it.shop = ojEdge("tab", ojKey("tab"));
  var rows = ojShopRows();
  for (var d = 1; d <= 9; d++) {
    var hit = ojEdge("d" + d, ojKey(String(d)));
    if (hit && G.ui.shop && d <= rows.length) { it.buy = rows[d - 1].id; G.ui.shopSel = d - 1; }
  }
  if (G.ui.card || G.ui.shop || G.ui.ending) { it.fwd = 0; it.strafe = 0; it.use = false; it.up = false; it.down = false; }
  if (G.ui.card || G.ui.ending) { it.dyaw = 0; it.dpitch = 0; }
  return it;
}
