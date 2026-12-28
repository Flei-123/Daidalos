function ojCardText(G) {
  return [
  ["Client: the City of Paris. Deadline: whenever you are done.", "text"],
  ["The real tower has 18,038 iron parts and 2.5 million rivets.", "text"],
  ["Ours is a scaled, playable version: " + G.totalGirders + " girders, " + ojMoney(G.bolts.length).slice(1) + " bolts.", "dim"],
  ["", "gap"],
  ["Starting kit: an eyeglass screwdriver, a ladder and $0.", "gold"],
  ["Pay: $3 a bolt, and scrap money by the kilo at the truck.", "text"],
  ["Rule: work top-down. A girder keeps its last bolt", "text"],
  ["while anything still standing rests on it.", "text"],
  ["", "gap"],
  ["WASD walk   Mouse look   Hold left mouse: unscrew", "dim"],
  ["E: carry, sell, shop   Space: climb/fly   C: down", "dim"]];
}

function ojCardBox(L, lines, title, ts, size) {
  var u = L.u, w = ojTextW(title, ts), col = 0;
  for (var j = 0; j < lines.length; j++) if (lines[j].length > 2) col = Math.max(col, ojTextW(lines[j][0], size) + 24 * u);
  for (var i = 0; i < lines.length; i++) w = Math.max(w, ojTextW(lines[i][0], size) + (lines[i].length > 2 ? col - ojTextW(lines[i][0], size) + ojTextW(lines[i][2], size) : 0));
  w = Math.min(L.W - 32 * u, w + 80 * u);
  var h = 90 * u + lines.length * 30 * u + 70 * u;
  return { x: (L.W - w) / 2, y: (L.H - h) / 2, w: w, h: h, col: col };
}

function ojCardLines(B, L, lines, size) {
  var u = L.u, y = B.y + 92 * u;
  for (var i = 0; i < lines.length; i++) {
    var k = lines[i][1], col = k === "gold" ? OJ_COL.gold : (k === "dim" ? OJ_COL.dim : OJ_COL.text);
    if (k !== "gap") OJ_OPS.push(["text", B.x + 40 * u, y, String(lines[i][0]), size, col]);
    if (lines[i].length > 2) OJ_OPS.push(["text", B.x + 40 * u + B.col, y, String(lines[i][2]), size, col]);
    y += 30 * u;
  }
}

function ojJobCardDraw(G) {
  var L = ojUiScale(), u = L.u, ts = 30 * u, size = 19 * u, title = "JOB #1: DISMANTLE THE EIFFEL TOWER";
  var lines = ojCardText(G), B = ojCardBox(L, lines, title, ts, size);
  OJ_OPS.push(["rect", 0, 0, L.W, L.H, 0x60000000]);
  ojPanel(B.x, B.y, B.w, B.h, u, true);
  OJ_OPS.push(["text", B.x + 40 * u, B.y + 22 * u, "ODD JOBS  -  CONTRACT", 16 * u, OJ_COL.dim]);
  OJ_OPS.push(["text", B.x + 40 * u, B.y + 46 * u, String(title), ts, OJ_COL.gold]);
  ojCardLines(B, L, lines, size);
  var btn = "Enter: take the job", bs = 22 * u, bw = ojTextW(btn, bs) + 40 * u;
  OJ_OPS.push(["rect", B.x + B.w / 2 - bw / 2, B.y + B.h - 58 * u, bw, bs + 20 * u, OJ_COL.gold]);
  ojTextC(B.x + B.w / 2, B.y + B.h - 48 * u, btn, bs, OJ_COL.ink);
}

function ojLawnCount(G) {
  var n = 0;
  for (var i = 0; i < G.girders.length; i++) {
    var st = G.girders[i].state;
    if (st === "ground" || st === "falling" || st === "carried") n++;
  }
  return n;
}

function ojLawnText(G) {
  var n = ojLawnCount(G);
  if (n === 0) return "Every girder is on the scrap truck. Paris has a very large empty lawn now.";
  if (n === 1) return "The last girder still lies on the lawn. Paris has a very large lawn now.";
  return n + " girders still lie on the lawn. Paris has a very large lawn now.";
}

function ojEndingLines(G) {
  return [["Time on the job", "text", ojClock(G.endT || G.t)],
          ["Bolts removed", "text", ojMoney(G.boltsRemoved).slice(1)],
          ["Girders down", "text", G.girdersDown + " of " + G.totalGirders],
          ["Girders sold for scrap", "text", G.girdersSold + " of " + G.totalGirders],
          ["Money earned", "gold", ojMoney(G.earned)],
          ["Cash in hand", "text", ojMoney(G.money)],
          ["", "gap"],
          [ojLawnText(G), "dim"]];
}

function ojEndingDraw(G) {
  var L = ojUiScale(), u = L.u, ts = 30 * u, size = 20 * u, title = "JOB DONE: THE EIFFEL TOWER IS GONE";
  var lines = ojEndingLines(G), B = ojCardBox(L, lines, title, ts, size);
  OJ_OPS.push(["rect", 0, 0, L.W, L.H, OJ_COL.backdrop]);
  ojPanel(B.x, B.y, B.w, B.h, u, true);
  OJ_OPS.push(["text", B.x + 40 * u, B.y + 22 * u, "ODD JOBS  -  JOB #1 COMPLETE", 16 * u, OJ_COL.dim]);
  OJ_OPS.push(["text", B.x + 40 * u, B.y + 46 * u, String(title), ts, OJ_COL.gold]);
  ojCardLines(B, L, lines, size);
  ojTextC(B.x + B.w / 2, B.y + B.h - 46 * u, "Next job: 10 million dominoes (coming soon)", 17 * u, OJ_COL.dim);
}
