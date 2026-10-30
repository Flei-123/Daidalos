function ojShopRows() {
  var rows = [];
  for (var i = 1; i < OJ_TOOLS.length; i++) rows.push(OJ_TOOLS[i]);
  for (var j = 1; j < OJ_MOBILITY.length; j++) rows.push(OJ_MOBILITY[j]);
  return rows;
}

function ojNearVan(G) {
  var v = G.plan.site.van, p = G.player.pos;
  return p[1] < 1.5 && Math.hypot(p[0] - v.door[0], p[2] - v.door[2]) <= v.radius;
}

function ojNearTruck(G) {
  var t = G.plan.site.truck, p = G.player.pos;
  return p[1] < 1.5 && Math.hypot(p[0] - t.bed[0], p[2] - t.bed[2]) <= t.dropRadius;
}

function ojBuyBlock(G, id) {
  var it = ojItem(id);
  if (!it) return "Unknown item";
  if (G.owned[id]) return "Owned";
  if (G.money < it.price) return "Need $" + (it.price - G.money) + " more";
  if (!ojNearVan(G)) return "Go to the job van";
  return "";
}

function ojBestTool(G) {
  var best = "eyeglass", sp = 0;
  for (var i = 0; i < OJ_TOOLS.length; i++) {
    var t = OJ_TOOLS[i];
    if (!t.auto && G.owned[t.id] && t.speed > sp) { sp = t.speed; best = t.id; }
  }
  return best;
}

function ojBuy(G, id) {
  var why = ojBuyBlock(G, id);
  if (why !== "") { ojHint(G, why, 2); return { ok: false, msg: why }; }
  var it = ojItem(id);
  G.money -= it.price;
  G.owned[id] = true;
  if (ojIsTool(id)) G.tool = ojBestTool(G);
  if (id === "jetpack") G.fuel = G.fuelMax;
  var msg = "Bought " + it.name;
  ojHint(G, msg, 2.5);
  ojLog(G, "OJ buy t=" + ojF1(G.t) + " item=" + id + " price=" + it.price + " money=" + G.money);
  ojAutosave(G);
  return { ok: true, msg: msg };
}
