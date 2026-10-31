var OJ_AUTO = { tgt: -1, goal: "", tt: 0, bad: {}, refuel: false, alt: {}, steal: 0 };
var OJ_AUTO_BAND = 4;
var OJ_AUTO_PRIO = ["screwdriver", "harness", "ratchet", "drill", "lift", "impact", "jetpack", "drone"];

function ojAutoGoal(G, g) {
  if (OJ_AUTO.goal === g) return;
  OJ_AUTO.goal = g;
  ojLog(G, "OJ auto t=" + ojF1(G.t) + " " + g);
}

function ojAutoFace(G, it, tx, ty, tz) {
  var e = ojEye(G), dx = tx - e[0], dy = ty - e[1], dz = tz - e[2];
  var yaw = Math.atan2(-dx, -dz) / OJ_DEG, pitch = Math.atan2(dy, Math.hypot(dx, dz)) / OJ_DEG;
  var d = yaw - G.player.yaw;
  d -= 360 * Math.floor((d + 180) / 360);
  it.dyaw = Math.max(-20, Math.min(20, d));
  it.dpitch = Math.max(-20, Math.min(20, pitch - G.player.pitch));
}

function ojAutoDescend(G, it) {
  var p = G.player.pos;
  it.down = true;
  if (G.player.mode === "walk" && p[1] > 0.05) {
    var r = Math.hypot(p[0], p[2]) || 1;
    ojAutoFace(G, it, p[0] + p[0] / r * 20, ojEye(G)[1], p[2] + p[2] / r * 20);
    it.fwd = 1;
  }
  return it;
}

function ojAutoWalk(G, it, x, z, near) {
  var p = G.player.pos;
  if (Math.hypot(x - p[0], z - p[2]) <= near) return true;
  if (p[1] > 0.05 && G.player.mode !== "fly") { ojAutoDescend(G, it); return false; }
  ojAutoFace(G, it, x, ojEye(G)[1], z);
  it.fwd = 1;
  return false;
}

function ojAutoDoable(G, gid) {
  if (G.girders[gid].state !== "standing" || ojLastBoltBlocker(G, gid) >= 0) return false;
  var g = G.plan.girders[gid];
  for (var k = 0; k < g.bolts.length; k++) if (!ojHeightOk(G.owned, g.bolts[k][1])) return false;
  return true;
}

function ojAutoStand(G, bi) {
  var b = G.bolts[bi].p, r = Math.hypot(b[0], b[2]), ox = r > 0.1 ? b[0] / r : 0, oz = r > 0.1 ? b[2] / r : 1;
  var k = OJ_AUTO.alt[bi] || 0, c = [1, 0, -1, 0][k], s = [0, 1, 0, -1][k];
  var dx = ox * c - oz * s, dz = ox * s + oz * c;
  return [b[0] + dx, Math.max(0, Math.min(ojMobilityCap(G), b[1] - OJ_EYE)), b[2] + dz];
}

function ojAutoStolen(G, dt, atHeight) {
  var A = OJ_AUTO;
  if (!atHeight || G.aim.bolt < 0 || G.aim.bolt === A.tgt) { A.steal = 0; return; }
  A.steal += dt;
  if (A.steal < 1.5) return;
  A.steal = 0;
  A.alt[A.tgt] = (A.alt[A.tgt] || 0) + 1;
  if (A.alt[A.tgt] > 3) { A.alt[A.tgt] = 0; A.bad[A.tgt] = 1; A.tgt = -1; }
}

function ojAutoStandOk(G, sp) {
  if (sp[1] <= 0.1 || G.owned.jetpack) return true;
  if (G.owned.lift && sp[1] <= OJ_LIFT_TOP) return true;
  var from = G.owned.lift ? OJ_LIFT_TOP : 0;
  return ojNearClimbable(G, sp[0], from, sp[2]) && ojNearClimbable(G, sp[0], sp[1], sp[2]);
}

function ojAutoBand(G, gid) {
  if (!G.owned.jetpack) return 0;
  return Math.floor((G.plan.height + 10 - G.plan.girders[gid].center[1]) / OJ_AUTO_BAND) * 1000;
}

function ojAutoPickBolt(G) {
  var p = G.player.pos, best = -1, bs = 1e9;
  for (var i = 0; i < G.bolts.length; i++) {
    var b = G.bolts[i];
    if (b.out || OJ_AUTO.bad[i] || !ojAutoDoable(G, b.gid) || ojBoltBlockHint(G, i) !== "") continue;
    if (!ojAutoStandOk(G, ojAutoStand(G, i))) continue;
    var s = Math.hypot(b.p[0] - p[0], b.p[2] - p[2]) + Math.abs(b.p[1] - p[1]) * 1.5 + ojAutoBand(G, b.gid);
    if (s < bs) { bs = s; best = i; }
  }
  return best;
}

function ojAutoSell(G, it) {
  ojAutoGoal(G, "sell");
  var bed = G.plan.site.truck.bed;
  if (ojNearTruck(G)) it.interact = true;
  else ojAutoWalk(G, it, bed[0], bed[2] + 4, 0.5);
  return it;
}

function ojAutoNextBuy(G) {
  for (var q = 0; q < OJ_AUTO_PRIO.length; q++) {
    var id = OJ_AUTO_PRIO[q];
    if (G.owned[id]) continue;
    return G.money >= ojItem(id).price ? id : "";
  }
  return "";
}

function ojAutoShop(G, it, id) {
  ojAutoGoal(G, "buy " + id);
  var door = G.plan.site.van.door;
  if (!ojNearVan(G)) { ojAutoWalk(G, it, door[0], door[2] + 1.5, 0.5); return it; }
  if (!G.ui.shop) { it.shop = true; return it; }
  it.buy = id;
  return it;
}

function ojAutoGroundGirder(G) {
  var p = G.player.pos, gid = -1, bd = 1e9;
  for (var i = 0; i < G.girders.length; i++) {
    if (G.girders[i].state !== "ground") continue;
    var d = Math.hypot(G.girders[i].pos[0] - p[0], G.girders[i].pos[2] - p[2]);
    if (d < bd) { bd = d; gid = i; }
  }
  return gid;
}

function ojAutoFetch(G, it, gid) {
  ojAutoGoal(G, "fetch");
  var p = G.player, gp = G.girders[gid].pos;
  if (ojGirderAxisDist(G, gid, p.pos[0], p.pos[2]) < 2.5 && p.pos[1] < 1) { it.interact = true; return it; }
  if (p.pos[1] > 0.05 && p.mode !== "walk") return ojAutoDescend(G, it);
  ojAutoWalk(G, it, gp[0], gp[2], 0.5);
  return it;
}

function ojAutoNoJetCap(G) {
  return G.owned.lift ? (G.owned.harness ? 28 : 19) : (G.owned.harness ? 14 : 5);
}

function ojAutoUnscrew(G, it, dt) {
  var A = OJ_AUTO, p = G.player;
  A.tt += dt;
  if (A.tgt >= 0 && A.tt > 40) { A.bad[A.tgt] = 1; A.tgt = -1; }
  if (A.tgt < 0 || G.bolts[A.tgt].out || !ojAutoDoable(G, G.bolts[A.tgt].gid)) { A.tgt = ojAutoPickBolt(G); A.tt = 0; }
  if (A.tgt < 0 && Object.keys(A.bad).length > 0) { A.bad = {}; A.tgt = ojAutoPickBolt(G); }
  if (A.tgt < 0) { ojAutoGoal(G, "idle"); if (p.pos[1] > 0.05) ojAutoDescend(G, it); return it; }
  ojAutoGoal(G, "unscrew");
  var b = G.bolts[A.tgt].p, sp = ojAutoStand(G, A.tgt), want = sp[1];
  var hd = Math.hypot(sp[0] - p.pos[0], sp[2] - p.pos[2]);
  if (G.owned.jetpack) {
    if (G.fuel <= 0.05 && p.pos[1] < want - 0.3) A.refuel = true;
    if (A.refuel) {
      if (p.pos[1] > 0.05) return ojAutoDescend(G, it);
      if (G.fuel < G.fuelMax - 0.01) return it;
      A.refuel = false;
    }
  }
  if (hd > 1.2) {
    if (p.pos[1] > 0.05 && (hd > 6 || p.mode === "climb") && p.mode !== "fly" && p.mode !== "lift") { it.down = true; return it; }
    ojAutoFace(G, it, sp[0], ojEye(G)[1], sp[2]);
    it.fwd = 1;
    if (p.pos[1] < want - 0.5) it.up = true;
    return it;
  }
  if (p.pos[1] < want - 0.3) it.up = true;
  else if (p.pos[1] > want + 1.0) it.down = true;
  ojAutoStolen(G, dt, !it.up && !it.down);
  if (A.tgt < 0) return it;
  ojAutoFace(G, it, b[0], b[1], b[2]);
  it.use = G.aim.bolt >= 0;
  return it;
}

function ojAutoLawnBusy(G) {
  if (G.totalGirders - G.girdersDown > 1) return false;
  for (var i = 0; i < G.girders.length; i++) if (G.girders[i].state === "falling") return true;
  return false;
}

function ojAutoIntent(G, dt) {
  var it = ojEmptyIntent();
  if (G.ui.card) { it.confirm = true; return it; }
  if (G.done) return it;
  if (G.player.carrying >= 0) return ojAutoSell(G, it);
  var buy = ojAutoNextBuy(G);
  if (buy) return ojAutoShop(G, it, buy);
  if (G.ui.shop) { it.shop = true; return it; }
  var gid = ojNearestGround(G, 1e9);
  if (gid < 0) gid = ojAutoGroundGirder(G);
  if (gid >= 0) return ojAutoFetch(G, it, gid);
  if (ojAutoLawnBusy(G)) { ojAutoGoal(G, "clear lawn"); return it; }
  return ojAutoUnscrew(G, it, dt);
}
