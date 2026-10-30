function ojIsDown(G, gid) {
  return G.girders[gid].state !== "standing";
}

function ojLastBoltBlocker(G, gid) {
  var c = G.plan.girders[gid].carries;
  for (var i = 0; i < c.length; i++) if (!ojIsDown(G, c[i])) return c[i];
  return -1;
}

function ojBoltIsLast(G, bi) {
  var b = G.bolts[bi];
  return !b.out && G.girders[b.gid].boltsLeft === 1;
}

function ojBoltBlockHint(G, bi) {
  if (bi < 0 || bi >= G.bolts.length) return "";
  if (!ojBoltIsLast(G, bi)) return "";
  var bl = ojLastBoltBlocker(G, G.bolts[bi].gid);
  if (bl < 0) return "";
  return "Can't: " + G.plan.girders[bl].label + " still rests on this girder";
}

function ojCapWith(owned) {
  if (owned.jetpack) return 90;
  var base = owned.lift ? 14 : 0;
  var climb = owned.harness ? 14 : 5;
  return base + climb;
}

function ojMobilityCap(G) {
  return ojCapWith(G.owned);
}

function ojEye(G) {
  var p = G.player.pos;
  return [p[0], p[1] + OJ_EYE, p[2]];
}

function ojDist3(a, b) {
  var dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
  return Math.sqrt(dx * dx + dy * dy + dz * dz);
}

function ojHeightOk(owned, y) {
  return y <= ojCapWith(owned) + OJ_EYE + 1.2;
}

function ojNeedFor(G, y) {
  var trial = {};
  for (var k in G.owned) trial[k] = G.owned[k];
  for (var i = 1; i < OJ_MOBILITY.length; i++) {
    var m = OJ_MOBILITY[i];
    if (trial[m.id]) continue;
    trial[m.id] = true;
    if (ojHeightOk(trial, y)) return m.name;
  }
  return OJ_MOBILITY[OJ_MOBILITY.length - 1].name;
}

function ojBoltReachable(G, bi) {
  var b = G.bolts[bi];
  if (!ojHeightOk(G.owned, b.p[1])) return "Too high - need " + ojNeedFor(G, b.p[1]);
  if (ojDist3(ojEye(G), b.p) > OJ_REACH) return "Out of reach - get closer";
  return "";
}

function ojBoltWorkable(G, bi) {
  var b = G.bolts[bi];
  if (b.out || G.girders[b.gid].state !== "standing") return false;
  return true;
}

function ojRefuse(G, bi) {
  var gid = G.bolts[bi].gid;
  var bl = ojLastBoltBlocker(G, gid);
  var hint = ojBoltBlockHint(G, bi);
  ojHint(G, hint, 3);
  if (G.aim.refusedBolt !== bi) {
    G.aim.refusedBolt = bi;
    ojLog(G, "OJ refuse t=" + ojF1(G.t) + " gid=" + gid + " blocker=" + bl + " hint=\"" + hint + "\"");
  }
  G.aim.refused = true;
}
