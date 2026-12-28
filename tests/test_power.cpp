// The power grid without a scene: fuses, delays, batteries and that the same
// calls give the same state (src/game/power/power_grid.hpp).
#include "power_grid.hpp"

#include <cstdio>

using daipower::Memories;
using daipower::Part;

static int failures = 0;
#define CHECK(what) do { if (!(what)) { std::printf("FAIL line %d: %s\n", __LINE__, #what); ++failures; } } while (0)

namespace {

enum { GENERATOR = 1, FUSE_A, FUSE_B, LAMP_A, LAMP_B, PUMP, EMERGENCY };

Part part(uint32_t id, const char *name, const char *from) {
    Part p;
    p.id = id;
    p.name = name;
    p.from = from;
    return p;
}

std::vector<Part> rig() {
    std::vector<Part> parts = { part(GENERATOR, "generator", ""), part(FUSE_A, "a", "generator"),
                                part(FUSE_B, "b", "generator"),   part(LAMP_A, "lamp a", "a"),
                                part(LAMP_B, "lamp b", "b"),      part(PUMP, "pump", "b"),
                                part(EMERGENCY, "exit", "a") };
    parts[0].supply = 100;
    parts[1].fuse = parts[2].fuse = 60;
    parts[3].load = parts[4].load = 30;
    parts[5].load = 50;
    parts[5].off = true;
    parts[6].emergency = true;
    parts[6].battery = 100;
    return parts;
}

void run(const std::vector<Part> &parts, Memories *memory, int ticks) {
    for (int i = 0; i < ticks; ++i) daipower::advance(parts, memory);
}

void overload_blows_the_branch_not_the_generator() {
    std::vector<Part> parts = rig();
    Memories memory;
    run(parts, &memory, 2);
    CHECK(memory[LAMP_A].powered && memory[LAMP_B].powered && !memory[PUMP].powered && !memory[EMERGENCY].powered);
    CHECK(memory[GENERATOR].demand == 60);
    parts[5].off = false;           // 80 W on a 60 W fuse
    run(parts, &memory, 1);
    CHECK(memory[FUSE_B].tripped && !memory[GENERATOR].tripped);
    CHECK(!memory[LAMP_B].powered && !memory[PUMP].powered && memory[LAMP_A].powered);
    parts[5].from = "a";            // rerouted: now branch a carries 80 W
    memory[FUSE_B].tripped = false;
    run(parts, &memory, 1);
    CHECK(memory[FUSE_A].tripped && memory[LAMP_B].powered && !memory[LAMP_A].powered);
}

void floors_go_dark_one_after_the_other() {
    std::vector<Part> parts = rig();
    parts[1].delay = 10;
    parts[2].delay = 20;
    Memories memory;
    run(parts, &memory, 2);
    parts[0].off = true;
    run(parts, &memory, 5);
    CHECK(memory[LAMP_A].powered && memory[LAMP_B].powered);
    run(parts, &memory, 8);
    CHECK(!memory[LAMP_A].powered && memory[LAMP_B].powered);
    CHECK(memory[EMERGENCY].powered);
    run(parts, &memory, 12);
    CHECK(!memory[LAMP_B].powered);
}

void battery_runs_out_and_refills() {
    std::vector<Part> parts = rig();
    Memories memory;
    run(parts, &memory, 2);
    parts[1].off = true;
    run(parts, &memory, 100);
    CHECK(memory[EMERGENCY].powered);
    run(parts, &memory, 1);
    CHECK(!memory[EMERGENCY].powered);
    parts[1].off = false;
    run(parts, &memory, 101 * 4);
    CHECK(memory[EMERGENCY].drained == 0);
}

void starting_flickers_and_repeats() {
    std::vector<Part> parts = rig();
    parts[3].start = 60;
    Memories memory;
    run(parts, &memory, 2);
    CHECK(daipower::level(memory[LAMP_A], LAMP_A, 2) == 1);     // no flicker when the run begins
    parts[1].off = true;
    run(parts, &memory, 1);
    CHECK(daipower::level(memory[LAMP_A], LAMP_A, 3) == 0);
    parts[1].off = false;
    run(parts, &memory, 1);
    Memories again = memory;
    int dim = 0;
    for (int tick = 4; tick < 64; ++tick) {
        daipower::advance(parts, &memory);
        daipower::advance(parts, &again);
        const float now = daipower::level(memory[LAMP_A], LAMP_A, tick);
        CHECK(now == daipower::level(again[LAMP_A], LAMP_A, tick));
        dim += now < 1;
    }
    CHECK(dim > 5);
    CHECK(daipower::level(memory[LAMP_A], LAMP_A, 100) == 1);
}

void a_ring_of_cables_feeds_nothing() {
    std::vector<Part> parts = { part(1, "x", "y"), part(2, "y", "x") };
    Memories memory;
    run(parts, &memory, 2);
    CHECK(!memory[1].powered && !memory[2].powered);
}

}  // namespace

int main() {
    overload_blows_the_branch_not_the_generator();
    floors_go_dark_one_after_the_other();
    battery_runs_out_and_refills();
    starting_flickers_and_repeats();
    a_ring_of_cables_feeds_nothing();
    std::printf(failures ? "test_power: %d failed\n" : "test_power: all passed\n", failures);
    return failures ? 1 : 0;
}
