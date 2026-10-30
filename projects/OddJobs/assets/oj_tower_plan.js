var OJ_PLAN_CACHE = null;
var OJ_KINDS = ["chord", "ring", "brace", "arch", "beam", "plate", "spire"];
var OJ_CARRIER_KINDS = { chord: true, ring: true, beam: true, spire: true };
var OJ_ENV_NODE_BUDGET = 420;

function ojVsub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function ojVadd(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; }
function ojVmul(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; }
function ojVdot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
function ojVlen(a) { return Math.sqrt(ojVdot(a, a)); }
function ojVnorm(a) { var l = ojVlen(a); return l > 1e-9 ? ojVmul(a, 1 / l) : [0, 0, 0]; }
function ojVcross(a, b) {
  return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
}
function ojRound(v, d) { var m = Math.pow(10, d); return Math.round(v * m) / m; }
function ojVround(a, d) { return [ojRound(a[0], d), ojRound(a[1], d), ojRound(a[2], d)]; }

function ojQuatFromBasis(X, Y, Z) {
  var m00 = X[0], m10 = X[1], m20 = X[2];
  var m01 = Y[0], m11 = Y[1], m21 = Y[2];
  var m02 = Z[0], m12 = Z[1], m22 = Z[2];
  var tr = m00 + m11 + m22, x, y, z, w, s;
  if (tr > 0) {
    s = Math.sqrt(tr + 1) * 2; w = 0.25 * s;
    x = (m21 - m12) / s; y = (m02 - m20) / s; z = (m10 - m01) / s;
  } else if (m00 > m11 && m00 > m22) {
    s = Math.sqrt(1 + m00 - m11 - m22) * 2; x = 0.25 * s;
    w = (m21 - m12) / s; y = (m01 + m10) / s; z = (m02 + m20) / s;
  } else if (m11 > m22) {
    s = Math.sqrt(1 + m11 - m00 - m22) * 2; y = 0.25 * s;
    w = (m02 - m20) / s; x = (m01 + m10) / s; z = (m12 + m21) / s;
  } else {
    s = Math.sqrt(1 + m22 - m00 - m11) * 2; z = 0.25 * s;
    w = (m10 - m01) / s; x = (m02 + m20) / s; y = (m12 + m21) / s;
  }
  var l = Math.sqrt(x * x + y * y + z * z + w * w);
  return [x / l, y / l, z / l, w / l];
}

function ojFrame(a, b) {
  var Y = ojVnorm(ojVsub(b, a));
  var X = ojVcross(Y, [0, 1, 0]);
  if (ojVlen(X) < 1e-6) X = [1, 0, 0];
  X = ojVnorm(X);
  var Z = ojVnorm(ojVcross(X, Y));
  return { X: X, Y: Y, Z: Z, q: ojQuatFromBasis(X, Y, Z), len: ojVlen(ojVsub(b, a)) };
}

function ojHalfOuter(y) { return 1.2 + 13.8 * Math.exp(-y / 22); }
function ojHalfInner(y) { var t = Math.max(0, 1 - y / 28); return 0.5 + 9.0 * Math.pow(t, 1.25); }

var OJ_LEGS = [
  { name: "NE", sx: 1, sz: -1 }, { name: "NW", sx: -1, sz: -1 },
  { name: "SW", sx: -1, sz: 1 }, { name: "SE", sx: 1, sz: 1 }
];
var OJ_LEG_Y = [0, 3.5, 7, 10.5, 14, 17.5, 21, 24.5, 28];
var OJ_SHAFT_Y = [28, 32.5, 37, 42, 47, 52, 57, 62, 67];

function ojLegCorner(leg, c, y) {
  var w = ojHalfOuter(y), i = ojHalfInner(y), L = OJ_LEGS[leg];
  var xz = [[w, w], [w, i], [i, i], [i, w]][c];
  return [L.sx * xz[0], y, L.sz * xz[1]];
}
function ojShaftCorner(c, y) {
  var w = ojHalfOuter(y), s = [[1, 1], [1, -1], [-1, -1], [-1, 1]][c];
  return [s[0] * w, y, s[1] * w];
}
function ojLegNames(leg) {
  var L = OJ_LEGS[leg], ew = L.sx > 0 ? "east" : "west", ns = L.sz > 0 ? "south" : "north";
  var iew = L.sx > 0 ? "west" : "east", ins = L.sz > 0 ? "north" : "south";
  return { corners: ["outer", ew, "inner", ns],
           faces: [ew + " face", "inner " + ins + " face", "inner " + iew + " face", ns + " face"] };
}

function ojBuilder() {
  var B = { girders: [] };
  B.add = function (kind, label, leg, tier, a, b, w, d, nb, axis) {
    var f = ojFrame(a, b), id = B.girders.length;
    var g = { id: id, name: "G" + id, label: label, kind: kind, leg: leg, tier: tier,
              a: ojVround(a, 4), b: ojVround(b, 4), center: ojVround(ojVmul(ojVadd(a, b), 0.5), 4),
              size: [ojRound(w, 4), ojRound(f.len, 4), ojRound(d, 4)], q: f.q.map(function (v) { return ojRound(v, 6); }),
              mass: Math.max(40, Math.round(w * d * f.len * 7850 * 0.09)),
              bolts: ojBoltSpots(a, f, w, d, nb, kind, axis), restsOn: [], carries: [] };
    B.girders.push(g);
    return id;
  };
  B.rest = function (upper, lower) {
    if (lower < 0 || upper === lower) return;
    var g = B.girders[upper], h = B.girders[lower];
    if (g.restsOn.indexOf(lower) >= 0) return;
    g.restsOn.push(lower);
    h.carries.push(upper);
  };
  return B;
}

function ojBoltSpots(a, f, w, d, nb, kind, axis) {
  var c = ojVadd(a, ojVmul(f.Y, f.len * 0.5));
  var faces = [[f.X, w], [ojVmul(f.X, -1), w], [f.Z, d], [ojVmul(f.Z, -1), d]];
  var out = kind === "plate" ? [0, 1, 0] : ojVnorm([c[0] - axis[0], 0, c[2] - axis[2]]);
  if (ojVlen(out) < 0.5) out = [0, 0, 1];
  var best = 0;
  for (var i = 1; i < 4; i++) if (ojVdot(faces[i][0], out) > ojVdot(faces[best][0], out)) best = i;
  var fr = { 2: [0.15, 0.85], 3: [0.15, 0.5, 0.85], 4: [0.12, 0.32, 0.68, 0.88] }[nb];
  var res = [];
  for (var k = 0; k < fr.length; k++) {
    var p = ojVadd(a, ojVmul(f.Y, f.len * fr[k]));
    res.push(ojVround(ojVadd(p, ojVmul(faces[best][0], faces[best][1] * 0.5 + 0.04)), 4));
  }
  return res;
}

function ojBuildLegs(B, ids) {
  for (var leg = 0; leg < 4; leg++) {
    var nm = ojLegNames(leg), L = OJ_LEGS[leg];
    ids.legChord[leg] = []; ids.legRing[leg] = [];
    for (var t = 0; t < OJ_LEG_Y.length - 1; t++) {
      var y0 = OJ_LEG_Y[t], y1 = OJ_LEG_Y[t + 1], ym = (y0 + y1) / 2;
      var axis = [L.sx * (ojHalfOuter(ym) + ojHalfInner(ym)) / 2, 0, L.sz * (ojHalfOuter(ym) + ojHalfInner(ym)) / 2];
      var ch = [], rg = [];
      for (var c = 0; c < 4; c++) {
        ch.push(B.add("chord", L.name + " leg " + nm.corners[c] + " chord, tier " + t, leg, t,
                      ojLegCorner(leg, c, y0), ojLegCorner(leg, c, y1), 0.55, 0.55, 4, axis));
        if (t > 0) {
          B.rest(ch[c], ids.legChord[leg][t - 1][c]);
          B.rest(ch[c], ids.legRing[leg][t - 1][c]);
          B.rest(ch[c], ids.legRing[leg][t - 1][(c + 3) % 4]);
        }
      }
      for (var f = 0; f < 4; f++) {
        rg.push(B.add("ring", L.name + " leg ring, " + nm.faces[f] + ", tier " + t, leg, t,
                      ojLegCorner(leg, f, y1), ojLegCorner(leg, (f + 1) % 4, y1), 0.36, 0.36, 2, axis));
        B.rest(rg[f], ch[f]); B.rest(rg[f], ch[(f + 1) % 4]);
      }
      for (var e = 0; e < 4; e++) {
        var up = (t + e) % 2 === 0, lo = up ? e : (e + 1) % 4, hi = up ? (e + 1) % 4 : e;
        var br = B.add("brace", L.name + " leg brace, " + nm.faces[e] + ", tier " + t, leg, t,
                       ojLegCorner(leg, lo, y0), ojLegCorner(leg, hi, y1), 0.22, 0.22, 2, axis);
        B.rest(br, ch[lo]); B.rest(br, ch[hi]);
      }
      ids.legChord[leg].push(ch); ids.legRing[leg].push(rg);
    }
  }
}

function ojBuildArches(B, ids) {
  var sides = [{ n: "north", ax: 0, s: -1, legs: [1, 0] }, { n: "east", ax: 1, s: 1, legs: [0, 3] },
               { n: "south", ax: 0, s: 1, legs: [2, 3] }, { n: "west", ax: 1, s: -1, legs: [1, 2] }];
  var yf = 2.6, ya = 13.2, X0 = ojHalfInner(yf), N = 8;
  function pt(side, th) {
    var y = yf + (ya - yf) * Math.sin(th), u = -X0 * Math.cos(th), off = side.s * (ojHalfOuter(y) - 0.12);
    return side.ax === 0 ? [u, y, off] : [off, y, u];
  }
  for (var s = 0; s < 4; s++) {
    var sd = sides[s];
    for (var k = 0; k < N; k++) {
      var a = pt(sd, Math.PI * k / N), b = pt(sd, Math.PI * (k + 1) / N);
      var id = B.add("arch", sd.n + " arch, segment " + (k + 1), -1, Math.max(0, Math.min(3, Math.floor((a[1] + b[1]) / 7))), a, b, 0.6, 0.45, 2, [0, 0, 0]);
      var g = B.girders[id], leg = k < N / 2 ? sd.legs[0] : sd.legs[1];
      var t = Math.max(0, Math.min(3, Math.floor((g.center[1] - 1.75) / 3.5)));
      var corner = sd.ax === 0 ? 3 : 1;
      B.rest(id, ids.legChord[leg][t][corner]);
      B.rest(id, ids.legChord[leg][t][2]);
    }
  }
}

function ojBuildShaft(B, ids) {
  ids.shaftChord = []; ids.shaftRing = [];
  var legOf = [3, 0, 1, 2];
  for (var t = 0; t < OJ_SHAFT_Y.length - 1; t++) {
    var y0 = OJ_SHAFT_Y[t], y1 = OJ_SHAFT_Y[t + 1], ch = [], rg = [], tier = t + 8;
    var cn = ["SE", "NE", "NW", "SW"], fn = ["east", "north", "west", "south"];
    for (var c = 0; c < 4; c++) {
      ch.push(B.add("chord", "Shaft " + cn[c] + " chord, tier " + tier, -1, tier,
                    ojShaftCorner(c, y0), ojShaftCorner(c, y1), 0.46, 0.46, 4, [0, 0, 0]));
      if (t === 0) {
        var lg = legOf[c], top = OJ_LEG_Y.length - 2;
        B.rest(ch[c], ids.legChord[lg][top][0]);
        B.rest(ch[c], ids.legRing[lg][top][0]);
        B.rest(ch[c], ids.legRing[lg][top][3]);
      } else {
        B.rest(ch[c], ids.shaftChord[t - 1][c]);
        B.rest(ch[c], ids.shaftRing[t - 1][c]);
        B.rest(ch[c], ids.shaftRing[t - 1][(c + 3) % 4]);
      }
    }
    for (var f = 0; f < 4; f++) {
      rg.push(B.add("ring", "Shaft ring, " + fn[f] + " face, tier " + tier, -1, tier,
                    ojShaftCorner(f, y1), ojShaftCorner((f + 1) % 4, y1), 0.32, 0.32, 2, [0, 0, 0]));
      B.rest(rg[f], ch[f]); B.rest(rg[f], ch[(f + 1) % 4]);
    }
    for (var e = 0; e < 4; e++) {
      var n2 = (e + 1) % 4;
      var b1 = B.add("brace", "Shaft brace, " + fn[e] + " face, tier " + tier + ", rising", -1, tier,
                     ojShaftCorner(e, y0), ojShaftCorner(n2, y1), 0.2, 0.2, 2, [0, 0, 0]);
      var b2 = B.add("brace", "Shaft brace, " + fn[e] + " face, tier " + tier + ", falling", -1, tier,
                     ojShaftCorner(n2, y0), ojShaftCorner(e, y1), 0.2, 0.2, 2, [0, 0, 0]);
      B.rest(b1, ch[e]); B.rest(b1, ch[n2]); B.rest(b2, ch[e]); B.rest(b2, ch[n2]);
    }
    ids.shaftChord.push(ch); ids.shaftRing.push(rg);
  }
}

function ojSegDist(p, a, b) {
  var ab = ojVsub(b, a), t = ojVdot(ojVsub(p, a), ab) / Math.max(1e-9, ojVdot(ab, ab));
  t = Math.max(0, Math.min(1, t));
  var q = ojVadd(a, ojVmul(ab, t)), dx = p[0] - q[0], dz = p[2] - q[2];
  return Math.sqrt(dx * dx + dz * dz) + Math.abs(p[1] - q[1]) * 0.25;
}
function ojNearest(B, p, cands, n) {
  var sorted = cands.slice().sort(function (i, j) {
    var di = ojSegDist(p, B.girders[i].a, B.girders[i].b), dj = ojSegDist(p, B.girders[j].a, B.girders[j].b);
    return di !== dj ? di - dj : i - j;
  });
  return sorted.slice(0, n);
}

function ojBuildPlatform(B, P, rings, tier, cantPos, plateSplit) {
  var y = P.y, H = P.half, h = P.hole, w = ojHalfOuter(y);
  var sides = [{ n: "north", ax: 0, s: -1 }, { n: "east", ax: 1, s: 1 }, { n: "south", ax: 0, s: 1 }, { n: "west", ax: 1, s: -1 }];
  function at(sd, u, v) { return sd.ax === 0 ? [u, y, sd.s * v] : [sd.s * v, y, u]; }
  var beams = [];
  for (var s = 0; s < 4; s++) {
    var sd = sides[s], cants = [];
    for (var c = 0; c < cantPos.length; c++) {
      var u = cantPos[c] * (c % 2 === 0 ? -1 : 1);
      var cid = B.add("beam", P.name + " " + sd.n + " cantilever " + (c + 1), -1, tier, at(sd, u, w - 0.3), at(sd, u, H), 0.4, 0.45, 3, [0, 0, 0]);
      ojNearest(B, at(sd, u, w - 0.3), rings, 1).forEach(function (r) { B.rest(cid, r); });
      cants.push(cid); beams.push(cid);
    }
    for (var hf = 0; hf < 2; hf++) {
      var u0 = hf === 0 ? -H : 0, u1 = hf === 0 ? 0 : H;
      var bid = B.add("beam", P.name + " " + sd.n + " edge beam " + (hf + 1), -1, tier, at(sd, u0, H), at(sd, u1, H), 0.4, 0.45, 3, [0, 0, 0]);
      ojNearest(B, at(sd, (u0 + u1) / 2, H), cants, 1).forEach(function (r) { B.rest(bid, r); });
      beams.push(bid);
    }
    if (h > 0) {
      var hid = B.add("beam", P.name + " " + sd.n + " inner beam", -1, tier, at(sd, -h, h), at(sd, h, h), 0.36, 0.4, 3, [0, 0, 0]);
      B.rest(hid, ojNearest(B, at(sd, -h, h), rings, 1)[0]);
      B.rest(hid, ojNearest(B, at(sd, h, h), rings, 1)[0]);
      beams.push(hid);
    }
  }
  var py = y + 0.35, th = 0.2;
  for (var s2 = 0; s2 < 4; s2++) {
    var sd2 = sides[s2], lowFirst = s2 < 2, uA = lowFirst ? -H : -h, uB = lowFirst ? h : H;
    var vm = (h + H) / 2, step = (uB - uA) / plateSplit;
    for (var k = 0; k < plateSplit; k++) {
      var pa = at(sd2, uA + step * k, vm), pb = at(sd2, uA + step * (k + 1), vm);
      pa[1] = py; pb[1] = py;
      var pid = B.add("plate", P.name + " " + sd2.n + " deck plate " + (k + 1), -1, tier, pa, pb, H - h, th, 2, [0, 0, 0]);
      ojNearest(B, B.girders[pid].center, beams, 2).forEach(function (r) { B.rest(pid, r); });
    }
  }
  return beams;
}

function ojBuildSpire(B, ids) {
  var parts = [["Cabin", 67.45, 70.2, 2.4, 3], ["Lantern", 70.2, 72.6, 1.4, 3], ["Spire mast, lower", 72.6, 75.5, 0.7, 2],
               ["Spire mast, middle", 75.5, 78, 0.45, 2], ["Spire mast, top", 78, 80, 0.25, 2]];
  var prev = -1;
  for (var i = 0; i < parts.length; i++) {
    var p = parts[i];
    var id = B.add("spire", p[0], -1, 17 + i, [0, p[1], 0], [0, p[2], 0], p[3], p[3], p[4], [0, 0, 0]);
    if (prev < 0) ids.shaftRing[ids.shaftRing.length - 1].forEach(function (r) { B.rest(id, r); });
    else B.rest(id, prev);
    prev = id;
  }
}

function ojYawRotate(v, deg) {
  var r = deg * Math.PI / 180, c = Math.cos(r), s = Math.sin(r);
  return [v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c];
}

function ojSite() {
  var truck = { pos: [20, 0, 30], yaw: -90, dropRadius: 6 };
  truck.bed = ojVround(ojVadd(truck.pos, ojYawRotate([0, 1.35, 1.0], truck.yaw)), 3);
  var van = { pos: [-20, 0, 30], yaw: -90, radius: 5 };
  van.door = ojVround(ojVadd(van.pos, ojYawRotate([2.6, 0, 0], van.yaw)), 3);
  van.door[1] = 0;
  return { groundHalf: 120, spawn: { pos: [0, 0, 36], yaw: 0 }, truck: truck, van: van, lift: { pos: [0, 0, 12] } };
}

function ojTowerPlan() {
  if (OJ_PLAN_CACHE) return OJ_PLAN_CACHE;
  var B = ojBuilder(), ids = { legChord: [], legRing: [] };
  ojBuildLegs(B, ids);
  ojBuildArches(B, ids);
  var platforms = [
    { name: "Platform 1", y: 14, half: 10.5, hole: ojRound(ojHalfInner(14), 3) },
    { name: "Platform 2", y: 28, half: 6.6, hole: ojRound(ojHalfInner(28), 3) },
    { name: "Platform 3", y: 67, half: 3.2, hole: 0 }
  ];
  platforms.forEach(function (p) { p.deck = ojRound(p.y + 0.45, 3); });
  var lt = OJ_LEG_Y.length - 2;
  var r1 = [], r2 = [];
  for (var l = 0; l < 4; l++) { r1 = r1.concat(ids.legRing[l][3]); r2 = r2.concat(ids.legRing[l][lt]); }
  ojBuildPlatform(B, platforms[0], r1, 4, [6.4, 6.4], 3);
  ojBuildShaft(B, ids);
  ojBuildPlatform(B, platforms[1], r2, 8, [2.9, 2.9], 2);
  var p3 = ojBuildPlatform(B, platforms[2], ids.shaftRing[ids.shaftRing.length - 1], 16, [1.0, 1.0], 1);
  ojBuildSpire(B, ids);
  var bolts = 0, mass = 0;
  B.girders.forEach(function (g) { bolts += g.bolts.length; mass += g.mass; });
  OJ_PLAN_CACHE = { version: 1, height: 80, platforms: platforms, girders: B.girders, site: ojSite(),
                    totals: { girders: B.girders.length, bolts: bolts, mass: mass, envNodeBudget: OJ_ENV_NODE_BUDGET } };
  return OJ_PLAN_CACHE;
}

function ojTopDownOrder(plan) {
  var gs = plan.girders, n = gs.length, left = [], done = [], out = [];
  for (var i = 0; i < n; i++) { left.push(gs[i].carries.length); done.push(false); }
  var ready = [];
  for (var j = 0; j < n; j++) if (left[j] === 0) ready.push(j);
  while (ready.length > 0) {
    var bi = 0;
    for (var k = 1; k < ready.length; k++) {
      var a = gs[ready[k]], b = gs[ready[bi]];
      if (a.center[1] > b.center[1] || (a.center[1] === b.center[1] && a.id < b.id)) bi = k;
    }
    var g = ready[bi];
    ready.splice(bi, 1);
    done[g] = true; out.push(g);
    gs[g].restsOn.forEach(function (r) { left[r]--; if (left[r] === 0 && !done[r]) ready.push(r); });
  }
  return out;
}

function ojPlanValidate(plan) {
  var err = [], gs = plan.girders, names = {}, bolts = 0;
  if (gs.length < 450 || gs.length > 650) err.push("girder count " + gs.length + " outside 450..650");
  for (var i = 0; i < gs.length; i++) {
    var g = gs[i];
    if (g.id !== i) err.push("girder at index " + i + " has id " + g.id);
    if (g.name !== "G" + g.id) err.push("girder " + i + " has name " + g.name);
    if (names[g.name]) err.push("duplicate name " + g.name);
    names[g.name] = true;
    if (!g.label) err.push(g.name + " has no label");
    if (OJ_KINDS.indexOf(g.kind) < 0) err.push(g.name + " has bad kind " + g.kind);
    if (g.bolts.length < 2 || g.bolts.length > 4) err.push(g.name + " has " + g.bolts.length + " bolts");
    bolts += g.bolts.length;
    if (!(g.size[0] > 0 && g.size[1] > 0 && g.size[2] > 0)) err.push(g.name + " has a bad size");
    var ql = Math.sqrt(g.q[0] * g.q[0] + g.q[1] * g.q[1] + g.q[2] * g.q[2] + g.q[3] * g.q[3]);
    if (Math.abs(ql - 1) > 1e-3) err.push(g.name + " has a non-unit rotation");
    if (!(g.mass > 0)) err.push(g.name + " has no mass");
    if (g.carries.length > 0 && !OJ_CARRIER_KINDS[g.kind]) err.push(g.name + " is a " + g.kind + " but carries something");
    g.restsOn.forEach(function (r) {
      if (r < 0 || r >= gs.length || gs[r].carries.indexOf(g.id) < 0) err.push(g.name + " rests on G" + r + " which does not carry it");
    });
    g.carries.forEach(function (c) {
      if (c < 0 || c >= gs.length || gs[c].restsOn.indexOf(g.id) < 0) err.push(g.name + " carries G" + c + " which does not rest on it");
      else if (gs[c].center[1] < g.center[1] - 1e-6) err.push(g.name + " carries the lower G" + c);
    });
  }
  var order = ojTopDownOrder(plan);
  if (order.length !== gs.length) err.push("structure graph has a cycle: order covers " + order.length + " of " + gs.length);
  if (bolts > 2200) err.push("bolt count " + bolts + " above 2200");
  if (gs.length + bolts + OJ_ENV_NODE_BUDGET > 3400) err.push("node budget " + (gs.length + bolts + OJ_ENV_NODE_BUDGET) + " above 3400");
  return err;
}
