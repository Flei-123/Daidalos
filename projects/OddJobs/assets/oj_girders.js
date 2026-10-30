var OJ_CONE = 12;

function ojBoltGrid3(G) {
  if (G.boltGrid3) return G.boltGrid3;
  var grid = {};
  for (var b = 0; b < G.bolts.length; b++) {
    var p = G.bolts[b].p, k = ojCellKey(Math.floor(p[0] / OJ_CELL), Math.floor(p[2] / OJ_CELL)) * 64 + Math.max(0, Math.min(63, Math.floor(p[1] / OJ_CELL)));
    if (!grid[k]) grid[k] = [];
    grid[k].push(b);
  }
  G.boltGrid3 = grid;
  return grid;
}

function ojBoltsNear(G, e, r) {
  var grid = ojBoltGrid3(G), out = [];
  var y0 = Math.max(0, Math.floor((e[1] - r) / OJ_CELL)), y1 = Math.min(63, Math.floor((e[1] + r) / OJ_CELL));
  for (var cx = Math.floor((e[0] - r) / OJ_CELL); cx <= Math.floor((e[0] + r) / OJ_CELL); cx++)
    for (var cz = Math.floor((e[2] - r) / OJ_CELL); cz <= Math.floor((e[2] + r) / OJ_CELL); cz++) {
      var base = ojCellKey(cx, cz) * 64;
      for (var cy = y0; cy <= y1; cy++) {
        var c = grid[base + cy];
        if (c) for (var i = 0; i < c.length; i++) out.push(c[i]);
      }
    }
  return out;
}

function ojConeScan(G, maxDist, needReach) {
  var e = ojEye(G), f = ojForward(G), cc = Math.cos(OJ_CONE * OJ_DEG), best = -1, bd = 1e9;
  var cand = ojBoltsNear(G, e, maxDist);
  for (var c = 0; c < cand.length; c++) {
    var i = cand[c];
    var p = G.bolts[i].p, dx = p[0] - e[0], dy = p[1] - e[1], dz = p[2] - e[2];
    var d = Math.sqrt(dx * dx + dy * dy + dz * dz);
    if (d > maxDist || d > bd || (d === bd && i > best) || d < 1e-4) continue;
    if (!ojBoltWorkable(G, i)) continue;
    if ((dx * f[0] + dy * f[1] + dz * f[2]) / d < cc) continue;
    if (needReach && !ojHeightOk(G.owned, p[1])) continue;
    best = i; bd = d;
  }
  return best;
}

function ojAimBolt(G) {
  return ojConeScan(G, OJ_REACH, true);
}

function ojRemoveBolt(G, bi) {
  var b = G.bolts[bi], gs = G.girders[b.gid];
  b.out = true; b.drop = { y: b.p[1], v: 0 }; b.dirty = true;
  G.drops.push(bi);
  G.boltsRemoved++;
  G.money += OJ_BOLT_PAY; G.earned += OJ_BOLT_PAY;
  gs.boltsLeft--;
  if (gs.boltsLeft <= 0) ojStartFall(G, b.gid);
}

function ojWorkBolt(G, bi, holder, amount) {
  if (ojBoltBlockHint(G, bi) !== "") { ojRefuse(G, bi); holder.progress = 0; return "refused"; }
  holder.progress += amount;
  if (holder.progress < 1) return "work";
  holder.progress = 0;
  ojRemoveBolt(G, bi);
  return "out";
}

function ojAimStep(G, dt, it) {
  var bi = ojAimBolt(G), a = G.aim;
  if (bi !== a.bolt) { a.bolt = bi; a.progress = 0; a.refused = false; }
  if (!it.use || G.player.carrying >= 0) {
    a.progress = 0; a.refused = false; a.refusedBolt = -1;
    if (it.use && G.player.carrying >= 0) ojHint(G, "Hands full - drop the girder (E)", 1.2);
    return;
  }
  if (bi < 0) {
    var any = ojConeScan(G, 14, false);
    if (any >= 0) ojHint(G, ojBoltReachable(G, any) || "Out of reach - get closer", 1.2);
    return;
  }
  if (bi === G.drone.bolt) return;
  ojWorkBolt(G, bi, a, dt * ojToolSpeed(G) / 2.5);
}

function ojLandSpot(G, gid) {
  var g = G.plan.girders[gid], s = G.plan.site;
  var r0 = Math.sqrt(g.center[0] * g.center[0] + g.center[2] * g.center[2]);
  var ang = r0 > 0.5 ? Math.atan2(g.center[2], g.center[0]) : ojRand(G) * Math.PI * 2;
  ang += (ojRand(G) - 0.5) * 0.5;
  var r = Math.max(OJ_LAND_RADIUS, r0) + 1 + ojRand(G) * 5;
  var x = 0, z = 0;
  for (var k = 0; k < 12; k++) {
    x = Math.cos(ang) * r; z = Math.sin(ang) * r;
    var dt = Math.hypot(x - s.truck.pos[0], z - s.truck.pos[2]), dv = Math.hypot(x - s.van.pos[0], z - s.van.pos[2]);
    var dl = Math.hypot(x - s.lift.pos[0], z - s.lift.pos[2]);
    if (dt > 8 && dv > 7 && dl > 3) break;
    ang += 0.35;
  }
  return [x, g.size[2] / 2, z];
}

function ojStartFall(G, gid) {
  var gs = G.girders[gid], g = G.plan.girders[gid];
  var to = ojLandSpot(G, gid), psi = ojRand(G) * 180;
  var h = Math.max(0.2, g.center[1] - to[1]);
  var ta = ojRand(G) * Math.PI * 2;
  gs.state = "falling";
  gs.fall = { t: 0, dur: Math.max(0.5, Math.sqrt(2 * h / OJ_GRAVITY)), from: gs.pos.slice(), to: to,
              q0: gs.rot.slice(), q1: ojFlatQuat(psi), ax: [Math.cos(ta), 0, Math.sin(ta)] };
  G.girdersDown++;
  ojLog(G, "OJ fall t=" + ojF1(G.t) + " gid=" + gid + " down=" + G.girdersDown);
  if (G.girdersDown >= G.totalGirders && !G.done) {
    G.done = true; G.endT = G.t; G.ui.ending = true; G.ui.shop = false;
    ojLog(G, "OJ done t=" + ojF1(G.t) + " bolts=" + G.boltsRemoved + " money=" + G.money);
  }
}

function ojLand(gs) {
  gs.pos = gs.fall.to.slice(); gs.rot = gs.fall.q1.slice();
  gs.fall = null; gs.state = "ground"; gs.dirty = true;
}

function ojFallStep(G, dt) {
  for (var i = 0; i < G.girders.length; i++) {
    var gs = G.girders[i];
    if (gs.state !== "falling") continue;
    var f = gs.fall;
    f.t += dt;
    var s = Math.min(1, f.t / f.dur), e = s * s * (3 - 2 * s);
    if (s >= 1) { ojLand(gs); continue; }
    gs.pos = [f.from[0] + (f.to[0] - f.from[0]) * e, f.from[1] + (f.to[1] - f.from[1]) * s * s, f.from[2] + (f.to[2] - f.from[2]) * e];
    gs.rot = ojQuatMul(ojAxisQuat(f.ax[0], 0, f.ax[2], 360 * s), ojSlerp(f.q0, f.q1, s));
    gs.dirty = true;
  }
  var keep = [];
  for (var j = 0; j < G.drops.length; j++) {
    var b = G.drops[j], d = G.bolts[b].drop;
    if (!d) continue;
    d.v -= OJ_GRAVITY * dt; d.y += d.v * dt;
    G.bolts[b].dirty = true;
    if (d.y <= 0.1) G.bolts[b].drop = null; else keep.push(b);
  }
  G.drops = keep;
}

function ojGirderAxisDist(G, gid, x, z) {
  var gs = G.girders[gid], g = G.plan.girders[gid];
  var ax = ojQuatRot(gs.rot, [0, 1, 0]), hl = g.size[1] / 2;
  var a = [gs.pos[0] - ax[0] * hl, 0, gs.pos[2] - ax[2] * hl], b = [gs.pos[0] + ax[0] * hl, 0, gs.pos[2] + ax[2] * hl];
  return ojSegDist([x, 0, z], a, b);
}

function ojNearestGround(G, maxD) {
  var p = G.player.pos, best = -1, bd = maxD;
  if (p[1] > 1) return -1;
  for (var i = 0; i < G.girders.length; i++) {
    if (G.girders[i].state !== "ground") continue;
    var d = ojGirderAxisDist(G, i, p[0], p[2]);
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

function ojCarryPlace(G) {
  var p = G.player, gid = p.carrying;
  if (gid < 0) return;
  var gs = G.girders[gid], y = p.yaw * OJ_DEG;
  gs.pos = [p.pos[0] + Math.cos(y) * 0.6, p.pos[1] + 1.45, p.pos[2] - Math.sin(y) * 0.6];
  gs.rot = ojFlatQuat(p.yaw);
  gs.dirty = true;
}

function ojDropCarried(G) {
  var p = G.player, gid = p.carrying, gs = G.girders[gid], g = G.plan.girders[gid], y = p.yaw * OJ_DEG;
  gs.pos = [p.pos[0] + Math.cos(y) * 1.2, p.pos[1] + g.size[2] / 2, p.pos[2] - Math.sin(y) * 1.2];
  gs.rot = ojFlatQuat(p.yaw); gs.state = "ground"; gs.dirty = true;
  p.carrying = -1;
}

function ojBedLayout(G) {
  var tr = G.plan.site.truck, n = G.soldOrder.length, q = ojFlatQuat(tr.yaw), yr = tr.yaw * OJ_DEG;
  var stack = [0, 0];
  for (var i = 0; i < n; i++) {
    var gid = G.soldOrder[i], gs = G.girders[gid], g = G.plan.girders[gid];
    gs.dirty = true;
    if (i < n - OJ_BED_VISIBLE) { gs.pos = [0, OJ_PARK_Y, 0]; continue; }
    var col = (n - 1 - i) % 2, side = col === 0 ? -0.55 : 0.55;
    gs.pos = [tr.bed[0] + Math.cos(yr) * side, tr.bed[1] + stack[col] + g.size[2] / 2, tr.bed[2] - Math.sin(yr) * side];
    gs.rot = q.slice();
    stack[col] += g.size[2];
  }
}

function ojSell(G) {
  var gid = G.player.carrying, g = G.plan.girders[gid];
  G.player.carrying = -1;
  G.girders[gid].state = "sold";
  G.girdersSold++;
  G.soldOrder.push(gid);
  var pay = Math.round(g.mass * G.rate);
  G.money += pay; G.earned += pay;
  ojBedLayout(G);
  ojHint(G, "Sold " + g.label + " for $" + pay, 2);
  ojLog(G, "OJ sell t=" + ojF1(G.t) + " gid=" + gid + " mass=" + Math.round(g.mass) + " pay=" + pay + " money=" + G.money);
  ojAutosave(G);
}

function ojInteract(G) {
  var p = G.player;
  if (G.ui.shop) { G.ui.shop = false; return; }
  if (p.carrying >= 0) {
    if (ojNearTruck(G)) ojSell(G);
    else ojDropCarried(G);
    return;
  }
  if (ojNearVan(G)) { G.ui.shop = true; return; }
  var gid = ojNearestGround(G, 3.0);
  if (gid >= 0) { G.girders[gid].state = "carried"; p.carrying = gid; ojCarryPlace(G); return; }
  ojHint(G, ojNearTruck(G) ? "Bring a fallen girder here" : "Nothing to pick up here", 1.5);
}

function ojFinalBolt(G, bi) {
  return G.totalGirders - G.girdersDown <= 1 && ojBoltIsLast(G, bi);
}

function ojDroneEligible(G, bi) {
  return ojBoltWorkable(G, bi) && bi !== G.aim.bolt && !ojFinalBolt(G, bi) && ojBoltBlockHint(G, bi) === "";
}

function ojDroneStep(G, dt) {
  var d = G.drone, e = ojEye(G);
  if (!G.owned.drone) return;
  if (d.bolt >= 0 && (!ojDroneEligible(G, d.bolt) || ojDist3(e, G.bolts[d.bolt].p) > OJ_DRONE_RANGE)) { d.bolt = -1; d.progress = 0; }
  if (d.bolt < 0) {
    var bd = OJ_DRONE_RANGE, cand = ojBoltsNear(G, e, OJ_DRONE_RANGE);
    for (var c = 0; c < cand.length; c++) {
      var i = cand[c];
      if (G.bolts[i].out) continue;
      var dist = ojDist3(e, G.bolts[i].p);
      if ((dist < bd || (dist === bd && d.bolt >= 0 && i < d.bolt)) && ojDroneEligible(G, i)) { bd = dist; d.bolt = i; }
    }
  }
  if (d.bolt < 0) { d.pos = [e[0] + 1.2, e[1] + 1.4, e[2]]; return; }
  var bp = G.bolts[d.bolt].p;
  d.pos = [bp[0], bp[1] + 0.6, bp[2]];
  var bi = d.bolt;
  if (ojWorkBolt(G, bi, d, dt * OJ_DRONE_SPEED / 2.5) !== "work") d.bolt = -1;
}

function ojForceRemoveGirder(G, gid) {
  if (gid < 0 || gid >= G.girders.length || G.girders[gid].state !== "standing") return false;
  if (ojLastBoltBlocker(G, gid) >= 0) return false;
  var g0 = G.girders[gid].bolt0, n = G.plan.girders[gid].bolts.length;
  for (var k = 0; k < n; k++) if (!G.bolts[g0 + k].out) ojRemoveBolt(G, g0 + k);
  return true;
}

function ojApplyGirders(G) {
  for (var i = 0; i < G.girders.length; i++) {
    var gs = G.girders[i];
    if (!gs.dirty && !G.dirtyAll) continue;
    gs.dirty = false;
    if (gs.node < 0) continue;
    node.setPos(gs.node, gs.pos[0], gs.pos[1], gs.pos[2]);
    node.setRot(gs.node, gs.rot[0], gs.rot[1], gs.rot[2], gs.rot[3]);
  }
  for (var b = 0; b < G.bolts.length; b++) {
    var bs = G.bolts[b];
    if (!bs.dirty && !G.dirtyAll) continue;
    bs.dirty = false;
    if (bs.node < 0) continue;
    if (bs.drop) node.setPos(bs.node, bs.p[0], bs.drop.y, bs.p[2]);
    else if (bs.out) node.setPos(bs.node, 0, OJ_PARK_Y, 0);
    else node.setPos(bs.node, bs.p[0], bs.p[1], bs.p[2]);
  }
  G.dirtyAll = false;
  if (ojN.aim >= 0) {
    if (G.aim.bolt >= 0) { var p = G.bolts[G.aim.bolt].p; node.setPos(ojN.aim, p[0], p[1], p[2]); }
    else ojPark(ojN.aim);
  }
  if (ojN.drone >= 0) {
    if (G.owned.drone) node.setPos(ojN.drone, G.drone.pos[0], G.drone.pos[1], G.drone.pos[2]);
    else ojPark(ojN.drone);
  }
}
