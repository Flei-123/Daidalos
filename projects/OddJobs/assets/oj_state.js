var OJ_TOOLS = [
  { id: "eyeglass", name: "Eyeglass screwdriver", price: 0, speed: 1 },
  { id: "screwdriver", name: "Screwdriver", price: 50, speed: 3 },
  { id: "ratchet", name: "Ratchet", price: 400, speed: 8 },
  { id: "drill", name: "Cordless drill", price: 2500, speed: 20 },
  { id: "impact", name: "Impact wrench", price: 15000, speed: 60 },
  { id: "drone", name: "Bolt drone", price: 80000, speed: 0, auto: true }
];
var OJ_MOBILITY = [
  { id: "ladder", name: "Ladder", price: 0 },
  { id: "harness", name: "Climbing harness", price: 300 },
  { id: "lift", name: "Scissor lift", price: 5000 },
  { id: "jetpack", name: "Jetpack", price: 40000 }
];

var OJ_SAVE_KEY = "oddjobs_job1";
var OJ_BOLT_PAY = 3;
var OJ_SCRAP_TOTAL = 210000;
var OJ_EYE = 1.75;
var OJ_REACH = 3.0;
var OJ_FUEL_MAX = 20;
var OJ_DRONE_RANGE = 15;
var OJ_DRONE_SPEED = 30;
var OJ_LAND_RADIUS = 17;
var OJ_PARK_Y = -60;
var OJ_BED_VISIBLE = 4;
var OJ_GRAVITY = 9.81;
var OJ_DEG = Math.PI / 180;

function ojItem(id) {
  for (var i = 0; i < OJ_TOOLS.length; i++) if (OJ_TOOLS[i].id === id) return OJ_TOOLS[i];
  for (var j = 0; j < OJ_MOBILITY.length; j++) if (OJ_MOBILITY[j].id === id) return OJ_MOBILITY[j];
  return null;
}

function ojIsTool(id) {
  for (var i = 0; i < OJ_TOOLS.length; i++) if (OJ_TOOLS[i].id === id) return true;
  return false;
}

function ojRand(G) {
  var x = G.rng | 0;
  x ^= x << 13; x ^= x >>> 17; x ^= x << 5;
  G.rng = x | 0;
  return (x >>> 0) / 4294967296;
}

function ojSeedState(seed) {
  var s = (Math.imul((seed | 0) ^ 0x5bd1e995, 0x27d4eb2d) ^ 0x9e3779b9) | 0;
  return s === 0 ? 0x1234567 : s;
}

function ojNewGame(seed) {
  var plan = ojTowerPlan();
  var sp = plan.site.spawn;
  var G = {
    plan: plan, t: 0, frame: 0, seed: seed, rng: ojSeedState(seed),
    money: 0, earned: 0, tool: "eyeglass", owned: { eyeglass: true, ladder: true },
    fuel: OJ_FUEL_MAX, fuelMax: OJ_FUEL_MAX,
    boltsRemoved: 0, girdersDown: 0, girdersSold: 0, totalGirders: plan.girders.length,
    girders: [], bolts: [], soldOrder: [], drops: [],
    player: { pos: [sp.pos[0], 0, sp.pos[2]], yaw: sp.yaw, pitch: 8, mode: "walk", carrying: -1 },
    aim: { bolt: -1, progress: 0, refused: false, refusedBolt: -1 },
    hint: { text: "", until: 0 },
    ui: { card: true, shop: false, shopSel: 0, ending: false },
    done: false, endT: 0, stopped: false,
    lift: { x: 0, z: 0, h: 0, out: false },
    drone: { bolt: -1, progress: 0, pos: [0, OJ_PARK_Y, 0] },
    climbRec: 0, nextStats: 30, nextSave: 15, quiet: false, noSave: false,
    rate: OJ_SCRAP_TOTAL / Math.max(1, plan.totals.mass), plates: [], plateTop: {}, dirtyAll: true
  };
  for (var i = 0; i < plan.girders.length; i++) {
    var g = plan.girders[i];
    G.girders.push({ state: "standing", boltsLeft: g.bolts.length, node: -1,
                     pos: g.center.slice(), rot: g.q.slice(), fall: null, dirty: true, bolt0: G.bolts.length });
    for (var k = 0; k < g.bolts.length; k++)
      G.bolts.push({ gid: i, k: k, p: g.bolts[k], out: false, node: -1, drop: null, dirty: true });
    if (g.kind === "plate") G.plates.push(i);
  }
  ojGridBuild(G);
  return G;
}

var OJ_CELL = 4;

function ojCellKey(cx, cz) {
  return (cx + 1024) * 4096 + cz + 1024;
}

function ojGridAdd(grid, x0, z0, x1, z1, v) {
  for (var cx = Math.floor(x0 / OJ_CELL); cx <= Math.floor(x1 / OJ_CELL); cx++)
    for (var cz = Math.floor(z0 / OJ_CELL); cz <= Math.floor(z1 / OJ_CELL); cz++) {
      var k = ojCellKey(cx, cz);
      if (!grid[k]) grid[k] = [];
      grid[k].push(v);
    }
}

function ojGridBuild(G) {
  G.boltGrid = {}; G.girderGrid = {};
  for (var b = 0; b < G.bolts.length; b++) { var p = G.bolts[b].p; ojGridAdd(G.boltGrid, p[0], p[2], p[0], p[2], b); }
  for (var i = 0; i < G.plan.girders.length; i++) {
    var g = G.plan.girders[i], r = 2.5;
    ojGridAdd(G.girderGrid, Math.min(g.a[0], g.b[0]) - r, Math.min(g.a[2], g.b[2]) - r, Math.max(g.a[0], g.b[0]) + r, Math.max(g.a[2], g.b[2]) + r, i);
  }
}

function ojGridQuery(grid, x, z, r) {
  var out = [];
  for (var cx = Math.floor((x - r) / OJ_CELL); cx <= Math.floor((x + r) / OJ_CELL); cx++)
    for (var cz = Math.floor((z - r) / OJ_CELL); cz <= Math.floor((z + r) / OJ_CELL); cz++) {
      var c = grid[ojCellKey(cx, cz)];
      if (c) for (var i = 0; i < c.length; i++) out.push(c[i]);
    }
  return out;
}

function ojPct(G) {
  return G.totalGirders > 0 ? 100 * G.girdersDown / G.totalGirders : 0;
}

function ojToolSpeed(G) {
  var it = ojItem(G.tool);
  return it && it.speed > 0 ? it.speed : 1;
}

function ojMobilityList(G) {
  var out = [];
  for (var i = 0; i < OJ_MOBILITY.length; i++) if (G.owned[OJ_MOBILITY[i].id]) out.push(OJ_MOBILITY[i].id);
  return out.join("+");
}

function ojLog(G, line) {
  if (!G.quiet) print(line);
}

function ojHint(G, text, secs) {
  G.hint.text = text;
  G.hint.until = G.t + (secs || 2.5);
}

function ojF1(v) {
  return (Math.round(v * 10) / 10).toFixed(1);
}
