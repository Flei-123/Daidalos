// ui.dump and ui.click of the agent tool.
#include "game_ui.hpp"

namespace daigame {

std::vector<daiui::Element> ui_elements() {
    if (!state().doc) return {};
    if (!game_ui().committed) ui_after_scripts(0);
    return game_ui().context->dump();
}

bool ui_click(const std::string &id, std::string *error) {
    if (!state().doc) {
        if (error) *error = "no game is running";
        return false;
    }
    daiui::Action action;
    if (!game_ui().context->click(id, &action, error)) return false;
    deliver_ui_action(action);
    return true;
}

}  // namespace daigame
