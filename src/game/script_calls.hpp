// The registry behind the scripts' native calls: one table per domain, each in
// its own file, dispatched by game_api.cpp.
#ifndef DAI_GAME_SCRIPT_CALLS_HPP
#define DAI_GAME_SCRIPT_CALLS_HPP

#include <cstddef>
#include <vector>

namespace daigame {

struct CallArgs {
    const char *text;
    const double *values;
    int count;
    double at(int i) const { return i >= 0 && i < count ? values[i] : 0; }
};

// __game(name, text, ...numbers) answers a number,
// __game_list(name, text, ...numbers) a list of them (empty: null).
struct NumberCall { const char *name; double (*run)(const CallArgs &); };
struct ListCall { const char *name; void (*run)(const CallArgs &, std::vector<double> *out); };

struct CallTable {
    const NumberCall *numbers = nullptr;
    size_t number_count = 0;
    const ListCall *lists = nullptr;
    size_t list_count = 0;
};

CallTable session_calls();      // game.*, game_api.cpp
CallTable shell_calls();        // game.pause and what a menu needs, game_shell.cpp
CallTable query_calls();        // physics.*, game_script_query.cpp
CallTable nav_calls();          // nav.*, game_nav.cpp
CallTable figure_calls();       // kit.figure, figure/figure_calls.cpp
CallTable tentacle_calls();     // kit.tentacle, figure/tentacle_calls.cpp
CallTable way_calls();          // ways of figures, figure/way_calls.cpp
CallTable pad_calls();          // input.pad(), game_pad_calls.cpp
CallTable decal_calls();        // kit.decal, decals/decal_calls.cpp
CallTable pose_calls();         // kit.clip, game_pose_calls.cpp
CallTable power_calls();        // kit.powered, power/power_calls.cpp
CallTable eyes_calls();         // kit.eyes, game_eyes.cpp
CallTable cutscene_calls();     // kit.cutscene, cutscene_calls.cpp
CallTable part_calls();         // kit.parts, parts/part_calls.cpp
CallTable sea_calls();          // water.*, storm.*, sea/sea_calls.cpp
CallTable flood_calls();        // water.depth and rooms, flood/flood_calls.cpp
CallTable destruction_calls(); // kit.breakable, destruction/destruction_calls.cpp
CallTable wildfire_calls();    // kit.wildfire and kit.crater, wildfire/wildfire_calls.cpp
CallTable net_calls();          // kit.net, game_net.cpp

}  // namespace daigame

#endif
