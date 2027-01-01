#include "wildfire.hpp"

#include "../decals/decals.hpp"
#include "../game_state.hpp"
#include "../staging.hpp"

#include "dai_emitter_presets.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float CELL = 1.5f;              // metres
const int BLOCK = 4;                  // cells per side that share one pair of emitters
const int MOST_CELLS = 256;           // per side
const uint32_t STEP_TICKS = 6;
const size_t MOST_BLOCKS_ALIGHT = 40; // the particle pool of the scene is shared

struct BlockNow { int cells = 0; float x = 0, z = 0; };

dai_emitter_desc look(const char *preset, float size, uint32_t seed) {
    const dai_emitter_preset &p = *dai_emitter_preset_named(preset);
    dai_emitter_desc d = dai_emitter_desc_default();
    const bool flame = !std::strcmp(p.look, "flame");
    d.blend = flame ? DAI_BLEND_FLAME : DAI_BLEND_SMOKE;
    const float glow = flame ? p.glow : 1;
    d.color_start = { p.color_start.x * glow, p.color_start.y * glow, p.color_start.z * glow };
    d.color_end = { p.color_end.x * glow, p.color_end.y * glow, p.color_end.z * glow };
    if (!flame) d.color_start = d.color_end = { 0.05f, 0.045f, 0.04f };
    d.box = { size, 0, size };
    d.rate = p.rate;
    d.lifetime = p.life; d.lifetime_jitter = p.life_jitter;
    d.speed = p.speed; d.speed_jitter = p.speed_jitter;
    d.spread_deg = p.spread; d.gravity = p.gravity; d.drag = p.drag;
    d.turbulence = p.turbulence; d.eddy_size = p.eddy;
    d.size_start = p.size_start * 2; d.size_end = p.size_end * 2;
    d.alpha_start = p.alpha_start; d.alpha_end = p.alpha_end; d.fade_in = p.fade_in;
    d.stretch = p.stretch; d.softness = p.softness;
    d.seed = seed;
    return d;
}

float height_at(float x, float z) {
    float y = 0;
    return ground_height(x, z, &y) ? y : 0;
}

void scorch_mark(const Wildfire &fire, float x, float z) {
    if (fire.scorch.empty()) return;
    LaidDecal d;
    d.material = fire.scorch;
    d.position = { x, height_at(x, z), z };
    d.rotation = decal_rotation({ 0, 1, 0 }, std::fmod(x * 12.9f + z * 7.7f, 6.28f));
    d.half_extent = { BLOCK * CELL * 0.75f, BLOCK * CELL * 0.75f, 2 };
    lay_decal(d);
}

void show(Wildfire &fire, size_t number, const BlockNow &now) {
    FireBlock &block = fire.blocks[number];
    if (!now.cells) {
        if (!block.on) return;
        dai_particles_enable(particles(), block.flame, 0);
        dai_particles_enable(particles(), block.smoke, 0);
        block.on = false;
        return;
    }
    const float x = now.x / now.cells, z = now.z / now.cells;
    const float size = CELL * std::sqrt((float)now.cells);
    dai_emitter_desc flame = look("fire", size, (uint32_t)number * 31 + 1);
    dai_emitter_desc smoke = look("smoke", size, (uint32_t)number * 31 + 2);
    flame.position = { x, height_at(x, z) + 0.2f, z };
    smoke.position = { x, flame.position.y + 1.2f, z };
    flame.rate = 4.0f + 2.5f * now.cells;
    smoke.rate = 0.4f + 0.15f * now.cells;
    smoke.speed *= 2;
    if (!block.made) {
        block.flame = dai_particles_add(particles(), &flame);
        block.smoke = dai_particles_add(particles(), &smoke);
        block.made = true;
    } else {
        dai_particles_describe(particles(), block.flame, &flame);
        dai_particles_describe(particles(), block.smoke, &smoke);
    }
    dai_particles_enable(particles(), block.flame, 1);
    dai_particles_enable(particles(), block.smoke, 1);
    block.on = true;
    if (!block.scorched) scorch_mark(fire, x, z);
    block.scorched = true;
}

void redraw(Wildfire &fire) {
    const daifire::Grid &grid = fire.grid;
    const int across = (grid.width() + BLOCK - 1) / BLOCK;
    std::vector<BlockNow> now(fire.blocks.size());
    for (int z = 0; z < grid.depth(); ++z)
        for (int x = 0; x < grid.width(); ++x) {
            if (grid.at(x, z) != daifire::Cell::burning) continue;
            BlockNow &block = now[(size_t)(z / BLOCK) * across + x / BLOCK];
            ++block.cells;
            block.x += fire.west + (x + 0.5f) * grid.cell();
            block.z += fire.north + (z + 0.5f) * grid.cell();
        }
    size_t shown = 0;
    for (size_t i = 0; i < now.size(); ++i) {
        if (now[i].cells && shown++ >= MOST_BLOCKS_ALIGHT) now[i] = {};
        show(fire, i, now[i]);
    }
}

}  // namespace

int make_wildfire(float x, float z, float size, const daifire::Rules &rules, const std::string &scorch) {
    WildfireRun &run = state().run.wildfire;
    const int cells = std::clamp((int)(size / CELL), 1, MOST_CELLS);
    Wildfire fire;
    fire.grid.make(cells, cells, CELL, rules);
    fire.west = x - cells * CELL / 2;
    fire.north = z - cells * CELL / 2;
    fire.scorch = scorch;
    const int across = (cells + BLOCK - 1) / BLOCK;
    fire.blocks.resize((size_t)across * across);
    run.fires.push_back(std::move(fire));
    return (int)run.fires.size();
}

bool ignite_at(float x, float z) {
    bool any = false;
    for (Wildfire &fire : state().run.wildfire.fires)
        any |= fire.grid.ignite((int)std::floor((x - fire.west) / fire.grid.cell()),
                                (int)std::floor((z - fire.north) / fire.grid.cell()));
    return any;
}

void update_wildfires() {
    WildfireRun &run = state().run.wildfire;
    if (run.fires.empty() || ++run.ticks % STEP_TICKS) return;
    for (Wildfire &fire : run.fires) {
        fire.grid.step((float)(STEP_TICKS * tick_seconds()));
        redraw(fire);
    }
}

}  // namespace daigame
