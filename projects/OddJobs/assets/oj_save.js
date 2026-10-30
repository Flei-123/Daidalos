function ojHasStore() {
  return typeof store === "object" && store !== null && typeof store.get === "function";
}

function ojStateCode(st) {
  if (st === "standing") return "s";
  if (st === "sold") return "x";
  return "g";
}

function ojRestPose(G, gid) {
  var gs = G.girders[gid], g = G.plan.girders[gid];
  if (gs.state === "falling") return { pos: gs.fall.to.slice(), rot: gs.fall.q1.slice() };
  if (gs.state === "carried") return { pos: [gs.pos[0], g.size[2] / 2, gs.pos[2]], rot: gs.rot.slice() };
  return { pos: gs.pos.slice(), rot: gs.rot.slice() };
}

function ojR4(v) {
  return Math.round(v * 10000) / 10000;
}

function ojSaveData(G) {
  var gcode = "", bcode = "", gp = [], owned = [];
  for (var k in G.owned) if (G.owned[k]) owned.push(k);
  owned.sort();
  for (var i = 0; i < G.girders.length; i++) {
    var c = ojStateCode(G.girders[i].state);
    gcode += c;
    if (c !== "g") continue;
    var r = ojRestPose(G, i);
    gp.push([i, ojR4(r.pos[0]), ojR4(r.pos[1]), ojR4(r.pos[2]), ojR4(r.rot[0]), ojR4(r.rot[1]), ojR4(r.rot[2]), ojR4(r.rot[3])]);
  }
  for (var b = 0; b < G.bolts.length; b++) bcode += G.bolts[b].out ? "1" : "0";
  return { v: 1, n: G.girders.length, nb: G.bolts.length, money: G.money, earned: G.earned, owned: owned,
           tool: G.tool, fuel: G.fuel, boltsRemoved: G.boltsRemoved, girdersDown: G.girdersDown,
           girdersSold: G.girdersSold, t: G.t, rng: G.rng, sold: G.soldOrder.slice(), g: gcode, gp: gp, b: bcode,
           done: G.done, endT: G.endT, pl: ojPlayerSave(G) };
}

function ojPlayerSave(G) {
  var p = G.player;
  return { pos: p.pos.slice(), yaw: p.yaw, pitch: p.pitch, mode: p.mode, vy: p.vy || 0, climbRec: G.climbRec,
           lift: [G.lift.x, G.lift.z, G.lift.h, G.lift.out ? 1 : 0] };
}

function ojPlayerLoad(G, pl) {
  if (!pl || !pl.pos || pl.pos.length !== 3 || !pl.lift) return;
  var p = G.player;
  p.pos = pl.pos.slice(); p.yaw = pl.yaw; p.pitch = pl.pitch; p.mode = pl.mode; p.vy = pl.vy;
  G.climbRec = pl.climbRec;
  G.lift.x = pl.lift[0]; G.lift.z = pl.lift[1]; G.lift.h = pl.lift[2]; G.lift.out = pl.lift[3] === 1;
}

function ojFnv(str, h) {
  for (var i = 0; i < str.length; i++) h = Math.imul(h ^ str.charCodeAt(i), 16777619);
  return h >>> 0;
}

function ojHex8(v) {
  var s = (v >>> 0).toString(16);
  while (s.length < 8) s = "0" + s;
  return s;
}

function ojDigest(G) {
  var d = ojSaveData(G);
  var pp = d.pl.pos.map(ojR4).join(",") + "," + ojR4(d.pl.yaw) + "," + ojR4(d.pl.pitch) + "," + d.pl.mode;
  var s = [d.money, d.earned, ojF1(d.t), pp, d.owned.join(","), d.tool, Math.round(d.fuel * 1000), d.boltsRemoved,
           d.girdersDown, d.girdersSold, d.g, d.b, JSON.stringify(d.gp)].join("|");
  return ojHex8(ojFnv(s, 2166136261)) + ojHex8(ojFnv(s, 0x811c9dc5 ^ 0x5f3759df));
}

function ojSave(G, key) {
  if (!ojHasStore()) return false;
  return store.set(key || OJ_SAVE_KEY, JSON.stringify(ojSaveData(G))) ? true : false;
}

function ojAutosave(G) {
  if (!G.noSave) ojSave(G);
}

function ojLoad(G, key) {
  if (!ojHasStore()) return false;
  var raw = store.get(key || OJ_SAVE_KEY), d = null;
  if (typeof raw !== "string" || raw.length === 0) return false;
  try { d = JSON.parse(raw); } catch (e) { return false; }
  if (!d || d.v !== 1 || d.n !== G.girders.length || d.nb !== G.bolts.length) return false;
  if (typeof d.g !== "string" || d.g.length !== d.n || typeof d.b !== "string" || d.b.length !== d.nb) return false;
  G.money = d.money; G.earned = d.earned; G.tool = d.tool; G.fuel = d.fuel;
  G.owned = {};
  for (var o = 0; o < d.owned.length; o++) G.owned[d.owned[o]] = true;
  G.boltsRemoved = d.boltsRemoved; G.girdersDown = d.girdersDown; G.girdersSold = d.girdersSold;
  G.t = d.t; G.rng = d.rng | 0; G.soldOrder = d.sold.slice();
  G.nextStats = (Math.floor(G.t / 30) + 1) * 30; G.nextSave = G.t + 15;
  for (var i = 0; i < G.girders.length; i++) {
    var gs = G.girders[i], c = d.g.charAt(i);
    gs.state = c === "s" ? "standing" : (c === "x" ? "sold" : "ground");
    gs.fall = null; gs.dirty = true;
    gs.boltsLeft = 0;
  }
  for (var j = 0; j < d.gp.length; j++) {
    var e = d.gp[j], g2 = G.girders[e[0]];
    g2.pos = [e[1], e[2], e[3]]; g2.rot = [e[4], e[5], e[6], e[7]];
  }
  for (var b = 0; b < G.bolts.length; b++) {
    var bs = G.bolts[b];
    bs.out = d.b.charAt(b) === "1"; bs.drop = null; bs.dirty = true;
    if (!bs.out) G.girders[bs.gid].boltsLeft++;
  }
  G.drops = [];
  ojBedLayout(G);
  G.done = d.done === true; G.endT = d.endT || 0;
  G.ui.ending = G.done;
  ojPlayerLoad(G, d.pl);
  G.player.carrying = -1;
  G.dirtyAll = true;
  return true;
}
