// The game's side of the one UI (dai_uikit.h): what goes in, what comes out, and when.
#ifndef DAI_GAME_UI_HPP
#define DAI_GAME_UI_HPP

#include "dai_script_ui.h"
#include "game_state.hpp"

#include <map>
#include <memory>

namespace daigame {

struct GameUi {
    std::unique_ptr<daiui::Context> context;
    std::vector<daiui::Action> inbox;
    std::map<std::string, daiui::Image> pictures;
    std::vector<dai_texture> textures;          // made for it, see release_ui
    uint32_t keys_held = 0;                     // of the last tick, to find the presses
    float pointer_x = 0, pointer_y = 0;
    bool pointer_used = false;
    bool committed = false;
    ~GameUi();
};

GameUi &game_ui();
dai_script_ui_host ui_script_host();
// Where a UI gets words, pictures, textures and fonts.
daiui::Host host_of(GameUi &ui);
// The built in look and the project's assets/ui.fss.
void load_ui_style();
void load_style(daiui::Context &context);
// Around the behaviours of a tick: what the player did goes in, what they declared is laid out.
void ui_before_scripts();
void ui_after_scripts(double dt);
// A recorded action of a replay (InputEvent::UI).
void apply_ui_event(const std::string &json);

}  // namespace daigame

#endif
