// Where a probe of the live grid lives in the textures. Probes sit at fixed
// places of the world, (cell + 0.5) * spacing, and the grid slides over them, so
// a slot is its cell modulo the count.

ivec3 probe_round(ivec3 cell, ivec3 count) {
    // +0.5 and not %: GLSL leaves % of negative numbers undefined
    return ivec3(floor((vec3(cell) + 0.5) / vec3(count)));
}

ivec3 probe_slot(ivec3 cell, ivec3 count) { return cell - count * probe_round(cell, count); }

// Tells the cells that share a slot apart, so a slot not computed since the grid
// moved is not taken for the new cell. Fits a half float together with "dead".
int probe_tag(ivec3 cell, ivec3 count) {
    ivec3 turn = probe_round(cell, count) & 7;
    return turn.x | turn.y << 3 | turn.z << 6;
}
