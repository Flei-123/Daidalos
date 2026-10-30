var OJ_SCN = { name: "", hold: false, freezeAt: 0.62, frames: 0, clean: false };

function ojScnPose(G, x, y, z, yaw, pitch) {
  G.player.pos = [x, y, z]; G.player.yaw = yaw; G.player.pitch = pitch; G.player.mode = "walk";
}

function ojScnFace(G, x, y, z, tx, ty, tz) {
  var dx = tx - x, dy = ty - (y + OJ_EYE), dz = tz - z;
  ojScnPose(G, x, y, z, Math.atan2(-dx, -dz) / OJ_DEG, Math.atan2(dy, Math.hypot(dx, dz)) / OJ_DEG);
}

function ojScnSettle(G, secs) {
  var it = ojEmptyIntent(), n = Math.round(secs * 60);
  for (var i = 0; i < n; i++) ojStep(G, 1 / 60, it);
}

function ojScnRemove(G, count) {
  var order = ojTopDownOrder(G.plan), done = 0;
  for (var i = 0; i < order.length && done < count; i++) if (ojForceRemoveGirder(G, order[i])) done++;
  ojScnSettle(G, 6);
  return done;
}

function ojScnSell(G, count) {
  var sold = 0, bed = G.plan.site.truck.bed, it = ojEmptyIntent();
  for (var i = 0; i < G.girders.length && sold < count; i++) {
    if (G.girders[i].state !== "ground") continue;
    var gp = G.girders[i].pos;
    ojScnPose(G, gp[0], 0, gp[2], 0, 0);
    it.interact = true; ojStep(G, 1 / 60, it);
    if (G.player.carrying !== i) continue;
    ojScnPose(G, bed[0], 0, bed[2] + 4, 0, 0);
    ojStep(G, 1 / 60, it);
    sold++;
  }
  it.interact = false;
  return sold;
}

function ojScnBuy(G, ids) {
  var door = G.plan.site.van.door;
  ojScnPose(G, door[0], 0, door[2] + 1.5, 0, 0);
  for (var i = 0; i < ids.length; i++) ojBuy(G, ids[i]);
}

function ojScnClear(G, gid, a, b) {
  var best = 1e9, mid = [(a[0] + b[0]) / 2, (a[2] + b[2]) / 2];
  var cand = ojGridQuery(G.girderGrid, mid[0], mid[1], 4);
  for (var c = 0; c < cand.length; c++) {
    var i = cand[c];
    if (i === gid) continue;
    var g = G.plan.girders[i], r = Math.max(g.size[0], g.size[2]) / 2 + 0.15;
    for (var s = 0; s <= 6; s++) {
      var t = s / 6 * 0.85, p = [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t];
      best = Math.min(best, ojSegDist(p, g.a, g.b) - r);
    }
  }
  return best;
}

function ojScnAimPick(G) {
  var best = null;
  for (var i = 0; i < G.bolts.length; i++) {
    var b = G.bolts[i], g = G.plan.girders[b.gid];
    if (b.p[1] < 1.2 || b.p[1] > 3.2 || G.girders[b.gid].boltsLeft < 2 || ojBoltBlockHint(G, i) !== "") continue;
    for (var k = 0; k < 8; k++) {
      var ang = k / 8 * Math.PI * 2, sx = b.p[0] + Math.cos(ang) * 2.1, sz = b.p[2] + Math.sin(ang) * 2.1;
      var eye = [sx, OJ_EYE, sz];
      if (ojDist3(eye, b.p) > OJ_REACH - 0.15) continue;
      var own = ojSegDist(eye, g.a, g.b) - Math.max(g.size[0], g.size[2]) / 2;
      var clr = Math.min(ojScnClear(G, b.gid, eye, b.p), own - 0.4);
      if (!best || clr > best.clr) best = { bi: i, x: sx, z: sz, clr: clr };
    }
  }
  return best;
}

function ojScnAim(G) {
  var pick = ojScnAimPick(G);
  if (!pick) return;
  var p = G.bolts[pick.bi].p;
  ojScnFace(G, pick.x, 0, pick.z, p[0], p[1], p[2]);
  OJ_SCN.hold = true;
}

function ojScnLongest(G) {
  var best = -1;
  for (var i = 0; i < G.girders.length; i++)
    if (G.girders[i].state === "ground" && (best < 0 || G.plan.girders[i].size[1] > G.plan.girders[best].size[1])) best = i;
  return best;
}

function ojScnTruck(G) {
  ojScnRemove(G, 40);
  ojScnSell(G, 4);
  var gid = ojScnLongest(G), gp = G.girders[gid].pos, bed = G.plan.site.truck.bed, it = ojEmptyIntent();
  ojScnPose(G, gp[0], 0, gp[2], 0, 0);
  it.interact = true; ojStep(G, 1 / 60, it);
  ojScnPose(G, bed[0] - 7.5, 0, bed[2] + 5.5, -90, 0);
  ojStep(G, 1 / 60, it);
  var d = G.girders[gid].pos, dx = d[0] - bed[0], dz = d[2] - bed[2], l = Math.hypot(dx, dz);
  ojScnFace(G, d[0] + dx / l * 2.4, 0, d[2] + dz / l * 2.4, bed[0], 0.6, bed[2]);
  ojStep(G, 1 / 60, ojEmptyIntent());
}

function ojScnEnding(G) {
  var c = G.plan.site.spawn.pos;
  ojScnRemove(G, G.totalGirders - 1);
  ojScnSell(G, G.totalGirders);
  ojScnRemove(G, 1);
  ojScnPose(G, c[0], 0, c[2] - 4, -18, 6);
}

function ojScnTower(G) {
  ojScnFace(G, 0, 7, 122, 0, 36, 0);
  OJ_SCN.clean = true;
  G.stopped = true;
}

function ojScenarioInit(G, name) {
  OJ_SCN.name = name;
  var c = G.plan.site.spawn.pos;
  if (name === "card") { ojScnPose(G, 0, 0, 104, 0, 17); return; }
  G.ui.card = false;
  if (name === "tower") { ojScnTower(G); return; }
  if (name === "base") ojScnPose(G, 3, 0, 21, 8, 52);
  else if (name === "aim") ojScnAim(G);
  else if (name === "shop") {
    ojScnRemove(G, 60); ojScnSell(G, 30); ojScnBuy(G, ["screwdriver", "harness", "ratchet", "drill"]);
    ojScnPose(G, G.plan.site.van.door[0], 0, G.plan.site.van.door[2] + 1.5, 0, 0);
    var it = ojEmptyIntent(); it.shop = true; ojStep(G, 1 / 60, it);
    G.ui.shopSel = 3;
  }
  else if (name === "truck") ojScnTruck(G);
  else if (name === "half") {
    ojScnRemove(G, Math.round(G.totalGirders * 0.5));
    ojScnSell(G, 12); ojScnBuy(G, ["screwdriver", "harness", "ratchet"]);
    ojScnPose(G, 5, 0, 70, 3, 16);
  }
  else if (name === "ending") ojScnEnding(G);
}

function ojScenarioIntent(G, dt) {
  var it = ojEmptyIntent();
  if (OJ_SCN.hold) it.use = true;
  return it;
}

function ojScenarioFrame(G, name) {
  OJ_SCN.frames++;
  if (OJ_SCN.clean) for (var id in ojN.hand) ojPark(ojN.hand[id]);
  if (OJ_SCN.hold && G.aim.progress >= OJ_SCN.freezeAt) { OJ_SCN.hold = false; G.stopped = true; }
}
