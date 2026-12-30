// What the running game keeps about its sounds, see game_sound_scene.cpp.
#ifndef DAI_GAME_SOUND_STATE_HPP
#define DAI_GAME_SOUND_STATE_HPP

#include "daidalos.h"
#include "dai_doc.h"
#include "sound_path.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daigame {

struct LiveSound {
    uint32_t handle = 0;
    dai_node follow = DAI_INVALID_NODE;
    dai_vec3 position{};
    SoundPath path;
};

struct ReverbZone {
    dai_node node = DAI_INVALID_NODE;
    std::string bus;
    float level = 0, fade = 0;
    dai_vec3 half{};
};

struct SoundScene {
    std::vector<LiveSound> live;        // every 3D sound that still plays
    std::vector<ReverbZone> zones;
    bool zones_built = false;
    bool script_listener = false;       // else the camera listens
    dai_vec3 listener{};
    size_t next_ray = 0;                // round robin over `live`
};

}  // namespace daigame

#endif
