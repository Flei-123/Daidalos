var M = {
  iron: "materials/oj_iron.daimat", deck: "materials/oj_deck.daimat", bolt: "materials/oj_bolt.daimat",
  ground: "materials/oj_ground.daimat", grass: "materials/oj_grass.daimat", path: "materials/oj_path.daimat",
  truck: "materials/oj_truck.daimat", bed: "materials/oj_truck_bed.daimat", van: "materials/oj_van.daimat",
  sign: "materials/oj_sign.daimat", tire: "materials/oj_tire.daimat", glass: "materials/oj_glass.daimat",
  lift: "materials/oj_lift.daimat", marker: "materials/oj_marker.daimat", leaf: "materials/oj_leaf.daimat"
};
var PARK = -60;

function clearScene() {
  var guard = 0;
  while (editor.count() > 0 && guard++ < 8000) {
    var id = editor.at(0);
    if (id < 0) break;
    editor.remove(id);
  }
}
function grp(name, parent) {
  var n = parent === undefined ? editor.add(name) : editor.add(name, parent);
  node.setNum(n, "renderer.enabled", 0);
  node.setNum(n, "blockout.kind", 0);
  return n;
}
function box(name, parent, px, py, pz, sx, sy, sz, mat) {
  var n = editor.add(name, parent);
  node.setNum(n, "blockout.kind", 1);
  node.setVec(n, "blockout.size", sx, sy, sz);
  node.setVec(n, "transform.position", px, py, pz);
  if (mat) editor.setMaterial(n, mat);
  return n;
}
function cyl(name, parent, px, py, pz, r, h, mat, seg) {
  var n = editor.add(name, parent);
  node.setNum(n, "blockout.kind", 2);
  node.setVec(n, "blockout.size", r * 2, h, r * 2);
  node.setNum(n, "blockout.segments", seg || 14);
  node.setVec(n, "transform.position", px, py, pz);
  if (mat) editor.setMaterial(n, mat);
  return n;
}
function rot(n, rx, ry, rz) { node.setVec(n, "transform.rotation", rx, ry, rz); return n; }

var GLYPH = {
  "O": [[1, 6, 3, 1], [1, 0, 3, 1], [0, 1, 1, 5], [4, 1, 1, 5]],
  "D": [[0, 0, 1, 7], [1, 6, 3, 1], [1, 0, 3, 1], [4, 1, 1, 5]],
  "J": [[1, 6, 4, 1], [3, 1, 1, 5], [1, 0, 2, 1], [0, 1, 1, 2]],
  "B": [[0, 0, 1, 7], [1, 6, 3, 1], [1, 3, 3, 1], [1, 0, 3, 1], [4, 4, 1, 2], [4, 1, 1, 2]],
  "S": [[1, 6, 4, 1], [0, 4, 1, 2], [1, 3, 3, 1], [4, 1, 1, 2], [0, 0, 4, 1]],
  " ": []
};
function writeWord(word, parent, x, cy, cz, width) {
  var cell = width / (word.length * 6 - 1), z0 = cz + width / 2;
  cy -= 3.5 * cell;
  for (var i = 0; i < word.length; i++) {
    var gl = GLYPH[word.charAt(i)] || [];
    for (var b = 0; b < gl.length; b++) {
      var r = gl[b];
      box("JobVan.Sign." + i + "_" + b, parent, x, cy + r[1] * cell + r[3] * cell / 2,
          z0 - (i * 6 + r[0]) * cell - r[2] * cell / 2, 0.06, r[3] * cell, r[2] * cell, M.sign);
    }
  }
}

function buildTower(plan) {
  var tower = grp("Tower"), bolts = grp("Bolts");
  for (var i = 0; i < plan.girders.length; i++) {
    var g = plan.girders[i];
    var n = box(g.name, tower, g.center[0], g.center[1], g.center[2], g.size[0], g.size[1], g.size[2],
                g.kind === "plate" ? M.deck : M.iron);
    node.setRot(n, g.q[0], g.q[1], g.q[2], g.q[3]);
    for (var k = 0; k < g.bolts.length; k++) {
      var p = g.bolts[k];
      var bn = cyl("B" + g.id + "_" + k, bolts, p[0], p[1], p[2], 0.11, 0.12, M.bolt, 8);
      var dx = p[0] - g.center[0], dz = p[2] - g.center[2];
      var nrm = g.kind === "plate" ? [0, 1, 0] : ojVnorm(ojVsub(p, ojVadd(g.a, ojVmul(ojVnorm(ojVsub(g.b, g.a)),
                ojVdot(ojVsub(p, g.a), ojVnorm(ojVsub(g.b, g.a)))))));
      if (ojVlen(nrm) < 0.5) nrm = ojVnorm([dx, 0, dz]);
      var f = ojFrame([0, 0, 0], nrm);
      node.setRot(bn, f.q[0], f.q[1], f.q[2], f.q[3]);
    }
  }
}

function buildGround(site) {
  var S = site.groundHalf * 2;
  var gnd = box("Ground", undefined, 0, -0.5, 0, S, 1, S, M.ground);
  box("Ground.Far", gnd, 0, -0.04, 0, S * 6, 1, S * 6, M.grass);
  var lawns = [[-17, 78, 18, 64], [17, 78, 18, 64], [-17, -78, 18, 64], [17, -78, 18, 64],
               [-62, 0, 40, 60], [62, 0, 40, 60], [-30, 30, 10, 10], [30, -30, 10, 10]];
  for (var i = 0; i < lawns.length; i++)
    box("Ground.Grass" + i, gnd, lawns[i][0], 0.51, lawns[i][1], lawns[i][2], 0.02, lawns[i][3], M.grass);
  box("Ground.PathSouth", gnd, 0, 0.52, 78, 7, 0.02, 84, M.path);
  box("Ground.PathNorth", gnd, 0, 0.52, -78, 7, 0.02, 84, M.path);
  box("Ground.PathEast", gnd, 78, 0.52, 0, 84, 0.02, 6, M.path);
  box("Ground.PathWest", gnd, -78, 0.52, 0, 84, 0.02, 6, M.path);
  var t = 0;
  for (var s = -1; s <= 1; s += 2)
    for (var k = 0; k < 7; k++) {
      var x = s * 29, z = 50 + k * 10;
      cyl("Ground.Tree" + t + ".Trunk", gnd, x, 2.0, z, 0.25, 3.0, M.tire, 8);
      box("Ground.Tree" + t + ".Crown", gnd, x, 4.6, z, 3.4, 3.2, 3.4, M.leaf);
      t++;
    }
}

function buildTruck(site) {
  var T = site.truck, tr = grp("ScrapTruck");
  node.setVec(tr, "transform.position", T.pos[0], T.pos[1], T.pos[2]);
  rot(tr, 0, T.yaw, 0);
  box("ScrapTruck.Chassis", tr, 0, 0.75, -0.2, 2.3, 0.35, 7.2, M.bed);
  box("ScrapTruck.Cab", tr, 0, 1.75, -2.6, 2.4, 1.9, 2.0, M.truck);
  box("ScrapTruck.Windshield", tr, 0, 2.2, -3.62, 2.0, 0.8, 0.06, M.glass);
  box("ScrapTruck.SideWindowL", tr, -1.22, 2.25, -2.6, 0.06, 0.7, 1.2, M.glass);
  box("ScrapTruck.SideWindowR", tr, 1.22, 2.25, -2.6, 0.06, 0.7, 1.2, M.glass);
  box("ScrapTruck.Grille", tr, 0, 1.25, -3.62, 2.0, 0.5, 0.06, M.tire);
  box("ScrapTruck.Bed", tr, 0, 1.25, 1.0, 2.4, 0.2, 4.6, M.bed);
  box("ScrapTruck.BedSideL", tr, -1.17, 1.75, 1.0, 0.06, 0.8, 4.6, M.truck);
  box("ScrapTruck.BedSideR", tr, 1.17, 1.75, 1.0, 0.06, 0.8, 4.6, M.truck);
  box("ScrapTruck.BedFront", tr, 0, 1.75, -1.27, 2.4, 0.8, 0.06, M.truck);
  box("ScrapTruck.BedBack", tr, 0, 1.6, 3.27, 2.4, 0.5, 0.06, M.truck);
  var wz = [-2.6, 0.6, 2.2];
  for (var i = 0; i < 3; i++)
    for (var s = 0; s < 2; s++)
      rot(cyl("ScrapTruck.Wheel" + i + "_" + s, tr, s ? 1.15 : -1.15, 0.5, wz[i], 0.5, 0.35, M.tire, 14), 0, 0, 90);
}

function buildVan(site) {
  var V = site.van, vn = grp("JobVan");
  node.setVec(vn, "transform.position", V.pos[0], V.pos[1], V.pos[2]);
  rot(vn, 0, V.yaw, 0);
  box("JobVan.Body", vn, 0, 1.55, 0.3, 2.1, 2.2, 4.4, M.van);
  box("JobVan.Hood", vn, 0, 1.0, -2.4, 2.0, 1.1, 1.1, M.van);
  box("JobVan.Windshield", vn, 0, 1.95, -1.93, 1.9, 0.9, 0.06, M.glass);
  box("JobVan.Stripe", vn, 1.06, 1.05, 0.3, 0.04, 0.22, 4.4, M.sign);
  box("JobVan.Door", vn, 1.06, 1.45, -1.25, 0.03, 1.6, 1.1, M.bed);
  box("JobVan.SignPanel", vn, 1.07, 2.05, 0.93, 0.04, 0.8, 2.85, M.tire);
  writeWord("ODD JOBS", vn, 1.11, 2.05, 0.93, 2.55);
  box("JobVan.Bumper", vn, 0, 0.45, -2.98, 2.1, 0.25, 0.08, M.bed);
  box("JobVan.Beacon", vn, 0, 2.72, 0.3, 0.9, 0.12, 0.3, M.sign);
  var wz = [-2.0, 1.7];
  for (var i = 0; i < 2; i++)
    for (var s = 0; s < 2; s++)
      rot(cyl("JobVan.Wheel" + i + "_" + s, vn, s ? 1.0 : -1.0, 0.42, wz[i], 0.42, 0.3, M.tire, 14), 0, 0, 90);
}

function buildLadder(root) {
  var ld = grp("Prop.Ladder", root);
  node.setVec(ld, "transform.position", 0, PARK, 0);
  box("Prop.Ladder.RailL", ld, -0.24, 2.75, 0, 0.06, 5.5, 0.08, M.lift);
  box("Prop.Ladder.RailR", ld, 0.24, 2.75, 0, 0.06, 5.5, 0.08, M.lift);
  for (var i = 0; i < 18; i++) box("Prop.Ladder.Rung" + i, ld, 0, 0.3 + i * 0.3, 0, 0.44, 0.04, 0.05, M.bed);
}

function buildLift(root) {
  var lf = grp("Prop.Lift", root);
  node.setVec(lf, "transform.position", 0, PARK, 0);
  box("Prop.Lift.Deck", lf, 0, -0.1, 0, 2.4, 0.2, 2.4, M.lift);
  box("Prop.Lift.RailF", lf, 0, 0.95, -1.15, 2.4, 0.06, 0.06, M.lift);
  box("Prop.Lift.RailB", lf, 0, 0.95, 1.15, 2.4, 0.06, 0.06, M.lift);
  box("Prop.Lift.RailL", lf, -1.15, 0.95, 0, 0.06, 0.06, 2.4, M.lift);
  var posts = [[-1.15, -1.15], [1.15, -1.15], [-1.15, 1.15], [1.15, 1.15]];
  for (var p = 0; p < 4; p++) box("Prop.Lift.Post" + p, lf, posts[p][0], 0.5, posts[p][1], 0.06, 1.0, 0.06, M.lift);
  var stages = 12, sh = 14.4 / stages, ang = Math.atan2(sh, 2.2) * 180 / Math.PI, len = Math.sqrt(sh * sh + 4.84);
  for (var s = 0; s < stages; s++) {
    var y = -0.2 - sh * (s + 0.5);
    for (var side = 0; side < 2; side++) {
      var x = side ? 1.0 : -1.0;
      rot(box("Prop.Lift.ArmA" + s + "_" + side, lf, x, y, 0, 0.08, 0.1, len, M.bed), ang, 0, 0);
      rot(box("Prop.Lift.ArmB" + s + "_" + side, lf, x, y, 0, 0.08, 0.1, len, M.bed), -ang, 0, 0);
    }
  }
  box("Prop.Lift.Base", lf, 0, -14.75, 0, 2.6, 0.5, 2.6, M.truck);
}

function buildDrone(root) {
  var dr = grp("Prop.Drone", root);
  node.setVec(dr, "transform.position", 0, PARK, 0);
  box("Prop.Drone.Body", dr, 0, 0, 0, 0.36, 0.12, 0.36, M.tire);
  box("Prop.Drone.Head", dr, 0, -0.1, -0.12, 0.12, 0.1, 0.12, M.lift);
  rot(box("Prop.Drone.ArmA", dr, 0, 0, 0, 0.9, 0.04, 0.05, M.bed), 0, 45, 0);
  rot(box("Prop.Drone.ArmB", dr, 0, 0, 0, 0.9, 0.04, 0.05, M.bed), 0, -45, 0);
  var r = 0.318;
  var rp = [[r, r], [-r, r], [r, -r], [-r, -r]];
  for (var i = 0; i < 4; i++) cyl("Prop.Drone.Rotor" + i, dr, rp[i][0], 0.05, rp[i][1], 0.17, 0.02, M.glass, 12);
  box("Prop.Drone.Led", dr, 0, 0.07, -0.18, 0.06, 0.03, 0.03, M.marker);
}

function handPart(kind, name, parent, px, py, pz, a, b, c, mat, tilt) {
  if (kind === "c") return rot(cyl(name, parent, px, py, pz, a, b, mat, 14), 90, 0, 0);
  var n = box(name, parent, px, py, pz, a, b, c, mat);
  return tilt ? rot(n, tilt, 0, 0) : n;
}
function buildHands(root) {
  var T = {
    eyeglass: [["c", 0, 0, 0, 0.008, 0.07, 0, "truck"], ["c", 0, 0, -0.055, 0.0025, 0.04, 0, "bolt"], ["c", 0, 0, 0.037, 0.009, 0.006, 0, "lift"]],
    screwdriver: [["c", 0, 0, 0, 0.016, 0.09, 0, "truck"], ["c", 0, 0, 0.047, 0.017, 0.006, 0, "tire"], ["c", 0, 0, -0.095, 0.004, 0.1, 0, "bolt"]],
    ratchet: [["b", 0, 0, -0.02, 0.02, 0.014, 0.13, "bolt"], ["b", 0, 0, 0.065, 0.026, 0.022, 0.08, "tire"], ["c", 0, 0, -0.095, 0.02, 0.026, 0, "bed"],
              ["c", 0, 0, -0.115, 0.012, 0.016, 0, "bolt"]],
    drill: [["b", 0, 0, -0.01, 0.045, 0.055, 0.12, "lift"], ["c", 0, 0, 0.055, 0.026, 0.02, 0, "tire"], ["b", 0, -0.065, 0.025, 0.032, 0.085, 0.036, "tire"],
            ["b", 0, -0.118, 0.025, 0.05, 0.028, 0.068, "tire"], ["c", 0, 0, -0.085, 0.014, 0.03, 0, "bed"], ["c", 0, 0, -0.115, 0.003, 0.04, 0, "bolt"]],
    impact: [["c", 0, 0, -0.012, 0.042, 0.15, 0, "lift"], ["c", 0, 0, 0.07, 0.044, 0.022, 0, "tire"],
             ["c", 0, 0, -0.105, 0.031, 0.05, 0, "tire"], ["b", 0, 0, -0.138, 0.016, 0.016, 0.024, "bed"],
             ["c", 0, 0, -0.165, 0.021, 0.045, 0, "bed"], ["b", 0, -0.085, 0.026, 0.038, 0.13, 0.048, "tire", -14],
             ["b", 0, -0.04, -0.016, 0.014, 0.03, 0.014, "bed"], ["b", 0, -0.165, 0.035, 0.078, 0.045, 0.115, "lift"],
             ["b", 0, -0.14, 0.035, 0.07, 0.01, 0.1, "tire"]],
    drone: [["b", 0, 0, 0, 0.11, 0.022, 0.07, "tire"], ["c", -0.028, 0.016, 0, 0.006, 0.014, 0, "lift"],
            ["c", 0.028, 0.016, 0, 0.006, 0.014, 0, "lift"], ["b", 0.045, 0.045, 0.03, 0.005, 0.07, 0.005, "bed"], ["b", 0, 0.012, -0.026, 0.02, 0.006, 0.006, "marker"]]
  };
  var ids = ["eyeglass", "screwdriver", "ratchet", "drill", "impact", "drone"];
  for (var i = 0; i < ids.length; i++) {
    var h = grp("Prop.Hand." + ids[i], root), parts = T[ids[i]];
    node.setVec(h, "transform.position", 0, PARK, 0);
    for (var k = 0; k < parts.length; k++) {
      var p = parts[k], mat = M[p[7] || "bed"];
      handPart(p[0], "Prop.Hand." + ids[i] + "." + k, h, p[1], p[2], p[3], p[4], p[5], p[6], mat, p[8] || 0);
    }
  }
}

function buildEnvironment(plan) {
  var site = plan.site;
  buildGround(site);
  buildTruck(site);
  buildVan(site);
  var props = grp("Props");
  buildLadder(props);
  buildLift(props);
  buildDrone(props);
  node.setVec(grp("Prop.AimMarker", props), "transform.position", 0, PARK, 0);
  buildHands(props);
  var sun = editor.add("Sun");
  node.setNum(sun, "renderer.enabled", 0);
  node.setNum(sun, "light.enabled", 1);
  node.setNum(sun, "light.mode", 3);
  node.setVec(sun, "light.color", 1.0, 0.88, 0.72);
  node.setNum(sun, "light.intensity", 1.25);
  rot(sun, 42, 215, 0);
  var cam = editor.add("Main Camera");
  node.setNum(cam, "renderer.enabled", 0);
  node.setNum(cam, "camera.enabled", 1);
  node.setNum(cam, "camera.fov", 70);
  node.setStr(cam, "node.tag", "MainCamera");
  node.setVec(cam, "transform.position", site.spawn.pos[0], site.spawn.pos[1] + 1.75, site.spawn.pos[2]);
  rot(cam, 0, site.spawn.yaw, 0);
  var gl = editor.add("GameLogic");
  node.setNum(gl, "renderer.enabled", 0);
  node.setStr(gl, "script", "oj_game.js{autoplay=false,seed=1}");
}

function noBodies() {
  for (var i = 0; i < editor.count(); i++) node.setNum(editor.at(i), "rigidbody.enabled", 0);
}

clearScene();
editor.begin("ODD JOBS - Eiffel Tower");
var OJ_SCENE_PLAN = ojTowerPlan();
buildTower(OJ_SCENE_PLAN);
buildEnvironment(OJ_SCENE_PLAN);
noBodies();
editor.commit();
editor.camera([0, 1.75, 36], [0, 20, 0], 70);
JSON.stringify({ nodes: editor.count(), girders: OJ_SCENE_PLAN.totals.girders, bolts: OJ_SCENE_PLAN.totals.bolts,
                 errors: ojPlanValidate(OJ_SCENE_PLAN) });
