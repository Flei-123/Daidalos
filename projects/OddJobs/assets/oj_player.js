var OJ_WALK = 4.5, OJ_CARRY_WALK = 2.6, OJ_CLIMB_WALK = 1.5, OJ_FLY_WALK = 6, OJ_LIFT_WALK = 2;
var OJ_LIFT_TOP = 14, OJ_LIFT_RATE = 2.2, OJ_THRUST = 5, OJ_GLIDE = 2;
var ojN = { cam: -1, hand: {}, ladder: -1, lift: -1, drone: -1, aim: -1 };
var OJ_HAND = { off: [0.37, -0.24, -0.82], yaw: 62, pitch: 10, spinning: { eyeglass: true, screwdriver: true } };

function ojQuatMul(a, b) {
  return [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
          a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
          a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
          a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
}

function ojQuatRot(q, v) {
  var x = q[0], y = q[1], z = q[2], w = q[3];
  var tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
  return [v[0] + w * tx + (y * tz - z * ty), v[1] + w * ty + (z * tx - x * tz), v[2] + w * tz + (x * ty - y * tx)];
}

function ojAxisQuat(ax, ay, az, deg) {
  var h = deg * OJ_DEG * 0.5, s = Math.sin(h);
  return [ax * s, ay * s, az * s, Math.cos(h)];
}

function ojYawPitchQuat(yd, pd) {
  return ojQuatMul(ojAxisQuat(0, 1, 0, yd), ojAxisQuat(1, 0, 0, pd));
}

function ojFlatQuat(psi) {
  return ojQuatMul(ojAxisQuat(0, 1, 0, psi), ojAxisQuat(1, 0, 0, -90));
}

function ojSlerp(a, b, t) {
  var d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  var bb = b;
  if (d < 0) { d = -d; bb = [-b[0], -b[1], -b[2], -b[3]]; }
  var k0 = 1 - t, k1 = t;
  if (d < 0.9995) {
    var th = Math.acos(d), s = Math.sin(th);
    k0 = Math.sin((1 - t) * th) / s; k1 = Math.sin(t * th) / s;
  }
  var r = [a[0] * k0 + bb[0] * k1, a[1] * k0 + bb[1] * k1, a[2] * k0 + bb[2] * k1, a[3] * k0 + bb[3] * k1];
  var n = Math.sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
  return [r[0] / n, r[1] / n, r[2] / n, r[3] / n];
}

function ojForward(G) {
  var y = G.player.yaw * OJ_DEG, p = G.player.pitch * OJ_DEG;
  return [-Math.sin(y) * Math.cos(p), Math.sin(p), -Math.cos(y) * Math.cos(p)];
}

function ojLocal(G, gid, x, y, z) {
  var g = G.plan.girders[gid];
  var q = [-g.q[0], -g.q[1], -g.q[2], g.q[3]];
  return ojQuatRot(q, [x - g.center[0], y - g.center[1], z - g.center[2]]);
}

function ojHalfUp(g) {
  var ux = ojQuatRot(g.q, [1, 0, 0])[1], uy = ojQuatRot(g.q, [0, 1, 0])[1], uz = ojQuatRot(g.q, [0, 0, 1])[1];
  return Math.abs(ux) * g.size[0] / 2 + Math.abs(uy) * g.size[1] / 2 + Math.abs(uz) * g.size[2] / 2;
}

function ojOnLiftDeck(G, x, z) {
  return G.lift.out && Math.abs(x - G.lift.x) < 1.2 && Math.abs(z - G.lift.z) < 1.2;
}

function ojFloorAt(G, x, z, y) {
  var best = 0;
  for (var i = 0; i < G.plates.length; i++) {
    var gid = G.plates[i];
    if (G.girders[gid].state !== "standing") continue;
    var g = G.plan.girders[gid];
    if (G.plateTop[gid] === undefined) G.plateTop[gid] = g.center[1] + ojHalfUp(g);
    var top = G.plateTop[gid];
    if (top > y + 0.45 || top <= best) continue;
    var l = ojLocal(G, gid, x, g.center[1], z);
    if (Math.abs(l[0]) <= g.size[0] / 2 + 0.3 && Math.abs(l[1]) <= g.size[1] / 2 + 0.3 && Math.abs(l[2]) <= g.size[2] / 2 + 0.3) best = top;
  }
  if (ojOnLiftDeck(G, x, z) && G.lift.h <= y + 0.45 && G.lift.h > best) best = G.lift.h;
  return best;
}

function ojSegDist(p, a, b) {
  var ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
  var l2 = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2];
  var t = l2 > 1e-9 ? ((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1] + (p[2] - a[2]) * ab[2]) / l2 : 0;
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  return ojDist3(p, [a[0] + ab[0] * t, a[1] + ab[1] * t, a[2] + ab[2] * t]);
}

var OJ_CLIMB_SPAN = 5, OJ_CLIMB_R = 1.5;

function ojNearClimbable(G, x, y, z) {
  var cand = ojGridQuery(G.girderGrid, x, z, 0);
  for (var c = 0; c < cand.length; c++) {
    var i = cand[c];
    if (G.girders[i].state !== "standing") continue;
    var g = G.plan.girders[i], r = OJ_CLIMB_R + Math.max(g.size[0], g.size[2]) / 2;
    if (Math.min(g.a[0], g.b[0]) - r > x || Math.max(g.a[0], g.b[0]) + r < x) continue;
    if (Math.min(g.a[2], g.b[2]) - r > z || Math.max(g.a[2], g.b[2]) + r < z) continue;
    if (Math.min(g.a[1], g.b[1]) - r > y + OJ_CLIMB_SPAN || Math.max(g.a[1], g.b[1]) + r < y) continue;
    for (var s = 0; s <= OJ_CLIMB_SPAN; s += 1) if (ojSegDist([x, y + s, z], g.a, g.b) < r) return true;
  }
  return false;
}

function ojPushOut(G, pos) {
  var s = G.plan.site, obs = [[s.truck.pos, 3.2], [s.van.pos, 2.6]];
  for (var i = 0; i < obs.length; i++) {
    var o = obs[i][0], r = obs[i][1];
    var dx = pos[0] - o[0], dz = pos[2] - o[2], d = Math.sqrt(dx * dx + dz * dz);
    if (d >= r || pos[1] > 3) continue;
    if (d < 1e-6) { dx = 1; dz = 0; d = 1; }
    pos[0] = o[0] + dx / d * r; pos[2] = o[2] + dz / d * r;
  }
  var lim = s.groundHalf - 2;
  pos[0] = Math.max(-lim, Math.min(lim, pos[0]));
  pos[2] = Math.max(-lim, Math.min(lim, pos[2]));
}

function ojClimbRecord(G) {
  var y = Math.floor(G.player.pos[1]);
  if (y > G.climbRec) {
    G.climbRec = y;
    ojLog(G, "OJ climb t=" + ojF1(G.t) + " y=" + y + " cap=" + ojMobilityCap(G));
  }
}

function ojMoveHoriz(G, dt, it) {
  var p = G.player, pos = p.pos;
  var f = it.fwd || 0, s = it.strafe || 0;
  var len = Math.sqrt(f * f + s * s);
  if (len < 1e-4) return;
  if (len > 1) { f /= len; s /= len; }
  var sp = p.mode === "climb" ? OJ_CLIMB_WALK : (p.mode === "fly" ? OJ_FLY_WALK : (p.mode === "lift" ? OJ_LIFT_WALK : OJ_WALK));
  if (p.carrying >= 0) sp = Math.min(sp, OJ_CARRY_WALK);
  var y = p.yaw * OJ_DEG, fx = -Math.sin(y), fz = -Math.cos(y);
  var nx = pos[0] + (fx * f - fz * s) * sp * dt, nz = pos[2] + (fz * f + fx * s) * sp * dt;
  if (p.mode === "climb" && !ojNearClimbable(G, nx, pos[1], nz)) {
    if (pos[1] - ojFloorAt(G, pos[0], pos[2], pos[1]) > 1.0) return;
    p.mode = "walk";
  }
  pos[0] = nx; pos[2] = nz;
  ojPushOut(G, pos);
  if (p.mode === "lift") { G.lift.x = pos[0]; G.lift.z = pos[2]; }
}

function ojGoUp(G, dt) {
  var p = G.player, pos = p.pos, cap = ojMobilityCap(G);
  var onLift = p.mode === "lift" || (p.mode === "walk" && ojOnLiftDeck(G, pos[0], pos[2]) && Math.abs(pos[1] - G.lift.h) < 0.05);
  var ground = p.mode === "walk" && pos[1] < 0.05;
  var jet = G.owned.jetpack && G.fuel > 0;
  var useLift = onLift ? G.lift.h < OJ_LIFT_TOP - 1e-6 : (ground && !jet);
  if (G.owned.lift && p.carrying < 0 && useLift) {
    if (!onLift) { G.lift.x = pos[0]; G.lift.z = pos[2]; G.lift.h = 0; G.lift.out = true; }
    p.mode = "lift";
    G.lift.h = Math.min(OJ_LIFT_TOP, G.lift.h + OJ_LIFT_RATE * dt);
    pos[1] = G.lift.h;
    return;
  }
  if (jet) {
    p.mode = "fly"; p.vy = 0;
    pos[1] = Math.min(cap, pos[1] + OJ_THRUST * dt);
    G.fuel = Math.max(0, G.fuel - dt);
    return;
  }
  if (p.carrying >= 0) { ojHint(G, "Drop the girder first (E)", 1.5); return; }
  var empty = G.owned.jetpack && pos[1] > 0.05 ? "Jetpack empty - land to refuel" : "";
  if (!ojNearClimbable(G, pos[0], pos[1], pos[2])) { ojHint(G, empty || "Nothing to climb here", 1.2); return; }
  if (pos[1] >= cap - 1e-6) { ojHint(G, empty || "Too high - need " + ojNeedFor(G, cap + OJ_EYE + 2), 1.5); return; }
  p.mode = "climb"; p.vy = 0;
  var ny = Math.min(cap, pos[1] + (G.owned.harness ? 2.5 : 1.5) * dt);
  if (ojNearClimbable(G, pos[0], ny, pos[2])) pos[1] = ny;
  else ojHint(G, empty || "Nothing to hold on to above - move closer", 1.2);
}

function ojGoDown(G, dt) {
  var p = G.player, pos = p.pos;
  if (p.mode === "walk" && ojOnLiftDeck(G, pos[0], pos[2]) && Math.abs(pos[1] - G.lift.h) < 0.05 && G.lift.h > 0) p.mode = "lift";
  if (p.mode === "lift") {
    G.lift.h = Math.max(0, G.lift.h - OJ_LIFT_RATE * dt);
    pos[1] = G.lift.h;
    if (G.lift.h <= 0) p.mode = "walk";
    return;
  }
  if (p.mode === "walk" && pos[1] > 0.05 && ojNearClimbable(G, pos[0], pos[1], pos[2])) p.mode = "climb";
  if (p.mode !== "climb" && p.mode !== "fly") return;
  pos[1] -= (p.mode === "fly" ? OJ_THRUST : 2.5) * dt;
  var fl = ojFloorAt(G, pos[0], pos[2], pos[1] + 0.5);
  if (pos[1] <= fl) { pos[1] = fl; p.mode = "walk"; }
}

function ojSettle(G, dt) {
  var p = G.player, pos = p.pos;
  if (p.mode === "climb" && (!ojNearClimbable(G, pos[0], pos[1], pos[2]) || pos[1] <= ojFloorAt(G, pos[0], pos[2], pos[1]) + 0.05)) p.mode = "walk";
  if (p.mode === "fly") {
    if (ojNearClimbable(G, pos[0], pos[1], pos[2])) { p.mode = "climb"; return; }
    pos[1] -= OJ_GLIDE * dt;
    var f2 = ojFloorAt(G, pos[0], pos[2], pos[1] + 0.3);
    if (pos[1] <= f2) { pos[1] = f2; p.mode = "walk"; }
    return;
  }
  if (p.mode === "lift") { pos[1] = G.lift.h; return; }
  if (p.mode !== "walk") return;
  var fl = ojFloorAt(G, pos[0], pos[2], pos[1]);
  if (pos[1] > fl + 1e-3) {
    p.vy = (p.vy || 0) - OJ_GRAVITY * dt;
    pos[1] += p.vy * dt;
    if (pos[1] <= fl) { pos[1] = fl; p.vy = 0; }
  } else { pos[1] = fl; p.vy = 0; }
}

function ojPlayerStep(G, dt, it) {
  var p = G.player;
  p.yaw += it.dyaw || 0;
  p.yaw = p.yaw - 360 * Math.floor((p.yaw + 180) / 360);
  p.pitch = Math.max(-85, Math.min(85, p.pitch + (it.dpitch || 0)));
  ojMoveHoriz(G, dt, it);
  if (it.up) ojGoUp(G, dt);
  else if (it.down) ojGoDown(G, dt);
  ojSettle(G, dt);
  if (p.mode === "lift" && G.lift.h >= OJ_LIFT_TOP - 0.01) {
    var fl = ojFloorAt(G, p.pos[0], p.pos[2], p.pos[1]);
    if (fl > 0 && fl !== G.lift.h && Math.abs(fl - G.lift.h) < 0.6) p.mode = "walk";
  }
  if (p.mode === "walk" && p.pos[1] < 0.05 && G.owned.jetpack) G.fuel = Math.min(G.fuelMax, G.fuel + 4 * dt);
  ojClimbRecord(G);
}

function ojPark(n) {
  if (n >= 0) node.setPos(n, 0, OJ_PARK_Y, 0);
}

function ojHandHidden(G) {
  if (G.ui.card || G.ui.ending) return true;
  return typeof OJ_SCN === "object" && (OJ_SCN.name === "truck" || OJ_SCN.name === "half");
}

function ojApplyHand(G, e, cq) {
  var hide = ojHandHidden(G);
  for (var id in ojN.hand) {
    var n = ojN.hand[id];
    if (id !== G.tool || hide) { ojPark(n); continue; }
    var off = ojQuatRot(cq, OJ_HAND.off);
    var work = G.aim.progress > 0, spin = work ? (OJ_HAND.spinning[id] ? G.t * 720 : Math.sin(G.t * 90) * 3) : 0;
    var tilt = ojQuatMul(ojAxisQuat(0, 1, 0, OJ_HAND.yaw), ojAxisQuat(1, 0, 0, OJ_HAND.pitch));
    var hq = ojQuatMul(cq, ojQuatMul(tilt, ojAxisQuat(0, 0, 1, spin)));
    node.setPos(n, e[0] + off[0], e[1] + off[1], e[2] + off[2]);
    node.setRot(n, hq[0], hq[1], hq[2], hq[3]);
  }
}

function ojApplyPlayer(G) {
  var p = G.player, e = ojEye(G), cq = ojYawPitchQuat(p.yaw, p.pitch);
  if (ojN.cam >= 0) { node.setPos(ojN.cam, e[0], e[1], e[2]); node.setRot(ojN.cam, cq[0], cq[1], cq[2], cq[3]); }
  ojApplyHand(G, e, cq);
  if (ojN.ladder >= 0) {
    if (p.mode === "climb" && !G.owned.harness) {
      var lq = ojAxisQuat(0, 1, 0, p.yaw), y = p.yaw * OJ_DEG;
      node.setPos(ojN.ladder, p.pos[0] - Math.sin(y) * 0.5, 0, p.pos[2] - Math.cos(y) * 0.5);
      node.setRot(ojN.ladder, lq[0], lq[1], lq[2], lq[3]);
    } else ojPark(ojN.ladder);
  }
  if (ojN.lift >= 0) {
    if (G.lift.out) node.setPos(ojN.lift, G.lift.x, G.lift.h, G.lift.z);
    else ojPark(ojN.lift);
  }
}
