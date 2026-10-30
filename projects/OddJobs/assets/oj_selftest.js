function ojTestLine(name, pass, kv) {
  print("OJ test " + name + " pass=" + (pass ? 1 : 0) + (kv ? " " + kv : ""));
  return pass;
}

function ojScratch(sd) {
  var S = ojNewGame(sd);
  S.quiet = true; S.noSave = true; S.ui.card = false;
  return S;
}

function ojPickLoadBearing(S) {
  var best = -1;
  for (var i = 0; i < S.plan.girders.length; i++) {
    var g = S.plan.girders[i];
    if (g.kind !== "chord" || g.carries.length === 0 || g.bolts.length < 2) continue;
    if (best < 0 || g.center[1] < S.plan.girders[best].center[1]) best = i;
  }
  return best;
}

function ojCarriedClosure(S, gid) {
  var seen = {}, stack = S.plan.girders[gid].carries.slice();
  while (stack.length) {
    var c = stack.pop();
    if (seen[c]) continue;
    seen[c] = true;
    var cc = S.plan.girders[c].carries;
    for (var i = 0; i < cc.length; i++) stack.push(cc[i]);
  }
  return seen;
}

function ojTestRefuseRelease(S) {
  var gid = ojPickLoadBearing(S);
  if (gid < 0) { ojTestLine("refuse", false, "reason=no-chord"); ojTestLine("release", false, "reason=no-chord"); return; }
  var g0 = S.girders[gid].bolt0, n = S.plan.girders[gid].bolts.length, early = 0;
  for (var k = 0; k < n - 1; k++) if (ojWorkBolt(S, g0 + k, { progress: 0 }, 1) === "out") early++;
  var last = g0 + n - 1, bl = ojLastBoltBlocker(S, gid), hint = ojBoltBlockHint(S, last);
  S.quiet = false;
  var r = ojWorkBolt(S, last, { progress: 0 }, 1);
  S.quiet = true;
  var label = bl >= 0 ? S.plan.girders[bl].label : "";
  var ok = early === n - 1 && r === "refused" && bl >= 0 && label !== "" && hint.indexOf(label) >= 0 && !S.bolts[last].out;
  ojTestLine("refuse", ok, "gid=" + gid + " blocker=" + bl + " bolts=" + n + " label=\"" + label + "\" hint=\"" + hint + "\"");
  var above = ojCarriedClosure(S, gid), order = ojTopDownOrder(S.plan), fails = 0, downed = 0;
  for (var i = 0; i < order.length; i++) {
    if (!above[order[i]]) continue;
    if (ojForceRemoveGirder(S, order[i])) downed++; else fails++;
  }
  var r2 = ojWorkBolt(S, last, { progress: 0 }, 1);
  var ok2 = fails === 0 && r2 === "out" && S.girders[gid].state === "falling" && ojLastBoltBlocker(S, gid) < 0;
  ojTestLine("release", ok2, "gid=" + gid + " above=" + downed + " refusals=" + fails + " state=" + S.girders[gid].state);
}

function ojPlatformBolt(S, py) {
  var best = -1, bd = 1e9;
  for (var i = 0; i < S.bolts.length; i++) {
    var g = S.plan.girders[S.bolts[i].gid];
    if (g.kind !== "beam" && g.kind !== "plate") continue;
    var d = Math.abs(S.bolts[i].p[1] - py);
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

function ojCanReachAt(S, bi) {
  var b = S.bolts[bi], cap = ojMobilityCap(S);
  S.player.pos = [b.p[0] + 0.5, Math.max(0, Math.min(cap, b.p[1] - OJ_EYE)), b.p[2]];
  return ojBoltReachable(S, bi) === "" ? 1 : 0;
}

function ojTestMobility(sd) {
  var sets = [["ladder", { ladder: true }, [0, 0, -1]], ["harness", { ladder: true, harness: true }, [1, 0, -1]],
              ["lift+harness", { ladder: true, harness: true, lift: true }, [-1, 1, -1]],
              ["jetpack", { ladder: true, jetpack: true }, [-1, 1, 1]]];
  for (var s = 0; s < sets.length; s++) {
    var S = ojScratch(sd), ok = true, kv = "set=" + sets[s][0];
    S.owned = sets[s][1]; S.owned.eyeglass = true;
    for (var p = 0; p < 3; p++) {
      if (sets[s][2][p] < 0) continue;
      var bi = ojPlatformBolt(S, S.plan.platforms[p].y), got = bi >= 0 ? ojCanReachAt(S, bi) : -1;
      if (got !== sets[s][2][p]) ok = false;
      kv += " p" + (p + 1) + "=" + got;
    }
    ojTestLine("mobility", ok, kv + " cap=" + ojMobilityCap(S));
  }
}

function ojTestSave(S, sd) {
  if (!ojHasStore()) { ojTestLine("save", false, "reason=no-store"); return; }
  var key = "oddjobs_selftest", d1 = ojDigest(S);
  var wrote = ojSave(S, key), T = ojScratch(sd), loaded = ojLoad(T, key), d2 = ojDigest(T);
  store.remove(key);
  ojTestLine("save", wrote && loaded && d1 === d2, "digest=" + d1 + " loaded=" + d2 + " bolts=" + T.boltsRemoved + " down=" + T.girdersDown);
}

function ojTestOrder(sd) {
  var S = ojScratch(sd), order = ojTopDownOrder(S.plan), fails = 0;
  for (var i = 0; i < order.length; i++) if (!ojForceRemoveGirder(S, order[i])) fails++;
  ojTestLine("order", fails === 0 && S.girdersDown === S.totalGirders && S.done,
             "girders=" + order.length + " refusals=" + fails + " pct=" + ojF1(ojPct(S)));
  for (var t = 0; t < 600; t++) ojFallStep(S, 1 / 60);
  var bad = 0, minR = 1e9;
  for (var g = 0; g < S.girders.length; g++) {
    var gs = S.girders[g], r = Math.hypot(gs.pos[0], gs.pos[2]);
    if (gs.state !== "ground" || Math.abs(gs.pos[1] - S.plan.girders[g].size[2] / 2) > 1e-6) bad++;
    minR = Math.min(minR, r);
  }
  ojTestLine("land", bad === 0 && minR >= OJ_LAND_RADIUS, "landed=" + (S.girders.length - bad) + " minRadius=" + ojF1(minR));
}

function ojSelfTest(sd) {
  var S = ojScratch(sd);
  var errs = ojPlanValidate(S.plan);
  ojTestLine("plan", errs.length === 0, "errors=" + errs.length + " girders=" + S.totalGirders + " bolts=" + S.bolts.length);
  ojTestRefuseRelease(S);
  ojTestMobility(sd);
  ojTestSave(S, sd);
  ojTestOrder(sd);
}
