// Touches: what two bodies did to each other this tick. One list, made once
// (touch_sense.cpp); the sound and the effect both read it, so they cannot drift apart.
#ifndef DAI_GAME_TOUCH_HPP
#define DAI_GAME_TOUCH_HPP

#include "daidalos.h"
#include "dai_doc.h"
#include "../game.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace daigame {

enum class Matter { METAL, WOOD, STONE, EARTH, SNOW, RUBBER, COUNT };
enum class TouchKind { HIT, SLIDE, ROLL, STEP };

const char *matter_name(Matter matter);
const char *touch_kind_name(TouchKind kind);
// `explicit_name` wins; else the words of the node's material and name decide.
Matter matter_of(const char *explicit_name, const std::string &material, const std::string &name, Matter otherwise);
// What two materials sound and look like together: soft ground swallows the rest.
Matter matter_of_pair(Matter a, Matter b);

struct Touch {
    TouchKind kind = TouchKind::HIT;
    Matter matter = Matter::WOOD;
    dai_node a = DAI_INVALID_NODE, b = DAI_INVALID_NODE;    // invalid: the world
    dai_vec3 point{}, normal{};
    float speed = 0;                // m/s: closing for a hit, along the surface else
    float impulse = 0;              // N s
    float strength = 0;             // 0..1
    float sound = 1, effect = 1;    // what the scene and both objects allow
};

struct BodyMotion {
    dai_vec3 linear{}, angular{};
};

struct TouchPair {
    uint64_t since = 0, seen = 0, sounded = 0;      // ticks + 1, 0 = never
};

// What has to be remembered between ticks; part of the run, so a new run is silent.
struct TouchMemory {
    std::map<std::pair<dai_body, dai_body>, TouchPair> pairs;
    std::map<dai_body, BodyMotion> motion;
    std::map<dai_body, uint64_t> steered;       // tick + 1 a script last set its velocity
    float budget = 0;               // touches that may still be reported
    uint32_t bursts = 0;            // made so far, seeds their dice
};

// What a node is made of for touches; no node: the ground of the scene.
Matter matter_of_node(dai_node node);

// A body its script keeps moving is a figure walking, not a thing being dragged.
void note_steered(dai_body body);
// The scene's and both objects' say: material, sound and effect of a touch between t->a and t->b.
void allow_touch(Touch *t);
std::vector<Touch> wheel_touches();             // tyres that slide or throw up loose ground, of every vehicle
std::vector<Touch> sense_touches();             // of the tick just simulated
// A foot of `walker` coming down at `foot`, on whatever is under it.
Touch step_touch(dai_node walker, dai_vec3 foot);
void sound_touches(const std::vector<Touch> &touches);
void burst_touches(const std::vector<Touch> &touches);
void expect_touch_effects();                    // after loading: pictures of the puffs
void update_touches();                          // once per tick, after physics

}  // namespace daigame

#endif
