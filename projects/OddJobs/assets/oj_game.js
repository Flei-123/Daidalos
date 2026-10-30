let autoplay = false;
let seed = 1;
let fresh = false;
let autoSteps = 1;
let stopAt = 0;
let selfTest = false;
let shot = "";
let mouseSens = 0.15;

include("oj_tower_plan.js");
include("oj_state.js");
include("oj_rules.js");
include("oj_player.js");
include("oj_input.js");
include("oj_girders.js");
include("oj_shop_logic.js");
include("oj_save.js");
include("oj_selftest.js");
include("oj_hud.js");
include("oj_shop_ui.js");
include("oj_cards.js");
include("oj_autoplay.js");
include("oj_scenario.js");

var G = null;

function ojStep(G, dt, it) {
  if (G.stopped) return;
  if (G.ui.card) {
    if (it.confirm) G.ui.card = false;
    return;
  }
  if (G.done) { ojFallStep(G, dt); return; }
  G.t += dt;
  G.frame++;
  if (it.shop) G.ui.shop = G.ui.shop ? false : ojNearVan(G);
  if (G.ui.shop && !ojNearVan(G)) G.ui.shop = false;
  if (it.buy) ojBuy(G, it.buy);
  if (it.interact) ojInteract(G);
  if (G.ui.shop) {
    ojPlayerStep(G, dt, { dyaw: it.dyaw, dpitch: it.dpitch });
    G.aim.progress = 0;
  } else {
    ojPlayerStep(G, dt, it);
    ojAimStep(G, dt, it);
  }
  ojCarryPlace(G);
  ojDroneStep(G, dt);
  ojFallStep(G, dt);
  if (G.hint.text && G.t > G.hint.until) G.hint.text = "";
  if (G.t >= G.nextStats) {
    G.nextStats += 30;
    ojLog(G, "OJ stats t=" + ojF1(G.t) + " money=" + G.money + " earned=" + G.earned + " tool=" + G.tool +
             " mobility=" + ojMobilityList(G) + " bolts=" + G.boltsRemoved + " down=" + G.girdersDown +
             " sold=" + G.girdersSold + " pct=" + ojF1(ojPct(G)));
  }
  if (G.t >= G.nextSave) { G.nextSave += 15; ojAutosave(G); }
  if (G.done) ojAutosave(G);
}

function ojApplyScene(G) {
  ojApplyGirders(G);
  ojApplyPlayer(G);
}

function ojFindChildren(groupName, prefix, map) {
  var grp = scene.find(groupName);
  if (grp < 0 || typeof scene.childCount !== "function") return;
  var n = scene.childCount(grp);
  for (var i = 0; i < n; i++) {
    var c = scene.childAt(grp, i);
    var nm = node.getStr(c, "node.name");
    if (typeof nm === "string" && nm.indexOf(prefix) === 0) map[nm] = Number(c);
  }
}

function ojNodeOf(map, name) {
  if (Object.prototype.hasOwnProperty.call(map, name)) return map[name];
  return Number(scene.find(name));
}

function ojCollectNodes(G) {
  var map = {};
  ojFindChildren("Tower", "G", map);
  ojFindChildren("Bolts", "B", map);
  for (var i = 0; i < G.girders.length; i++) G.girders[i].node = ojNodeOf(map, "G" + i);
  for (var b = 0; b < G.bolts.length; b++) G.bolts[b].node = ojNodeOf(map, "B" + G.bolts[b].gid + "_" + G.bolts[b].k);
  ojN.cam = Number(scene.find("Main Camera"));
  ojN.ladder = Number(scene.find("Prop.Ladder"));
  ojN.lift = Number(scene.find("Prop.Lift"));
  ojN.drone = Number(scene.find("Prop.Drone"));
  ojN.aim = Number(scene.find("Prop.AimMarker"));
  ojN.hand = {};
  for (var t = 0; t < OJ_TOOLS.length; t++) {
    var h = Number(scene.find("Prop.Hand." + OJ_TOOLS[t].id));
    if (h >= 0) ojN.hand[OJ_TOOLS[t].id] = h;
  }
  G.dirtyAll = true;
}

function ojParam(k, d) {
  if (typeof params !== "object" || params === null || !(k in params)) return d;
  var v = params[k];
  if (typeof d === "number") { v = Number(v); return isNaN(v) ? d : v; }
  if (typeof d === "boolean") return v === true || v === "true" || v === 1 || v === "1";
  return String(v);
}

function ojReadFields() {
  autoplay = ojParam("autoplay", autoplay); seed = ojParam("seed", seed); fresh = ojParam("fresh", fresh);
  autoSteps = ojParam("autoSteps", autoSteps); stopAt = ojParam("stopAt", stopAt); selfTest = ojParam("selfTest", selfTest);
  shot = ojParam("shot", shot); mouseSens = ojParam("mouseSens", mouseSens);
}

function init() {
  ojReadFields();
  var plan = ojTowerPlan();
  G = ojNewGame(seed);
  var loaded = false;
  if (!fresh) loaded = ojLoad(G);
  ojCollectNodes(G);
  print("OJ ready girders=" + plan.girders.length + " bolts=" + G.bolts.length + " mass=" + Math.round(plan.totals.mass) +
        " seed=" + seed + " loaded=" + (loaded ? 1 : 0));
  if (loaded) print("OJ loaded digest=" + ojDigest(G) + " t=" + ojF1(G.t) + " earned=" + G.earned + " money=" + G.money + " bolts=" + G.boltsRemoved + " down=" + G.girdersDown);
  if (selfTest) ojSelfTest(seed);
  if (shot) ojScenarioInit(G, shot);
}

function frame() {
  if (!G) return;
  var dt = (typeof state === "object" && state && state.dt > 0) ? Math.min(state.dt, 0.1) : 1 / 60;
  var n = Math.max(1, Math.floor(autoSteps));
  for (var i = 0; i < n && !G.stopped; i++) {
    var it = shot ? ojScenarioIntent(G, dt) : (autoplay ? ojAutoIntent(G, dt) : ojHumanIntent(G));
    ojStep(G, dt, it);
    if (stopAt > 0 && G.t >= stopAt && !G.stopped) {
      ojSave(G);
      print("OJ saved t=" + ojF1(G.t) + " earned=" + G.earned + " money=" + G.money + " digest=" + ojDigest(G));
      G.stopped = true;
    }
  }
  ojApplyScene(G);
  if (shot) ojScenarioFrame(G, shot);
  ojDrawUi(G);
}
