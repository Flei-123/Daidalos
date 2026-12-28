// The global `ui` of a behaviour (C++ side; docs/UI.md). The tree builders are JS, include/kit/ui.inl.
#ifndef DAI_SCRIPT_UI_H
#define DAI_SCRIPT_UI_H

#include "dai_script.h"
#include "dai_uikit.h"

struct dai_script_ui_host {
    daiui::Context *context = nullptr;
    // What players did and no behaviour has asked for yet; ui.show takes its layer's.
    std::vector<daiui::Action> *inbox = nullptr;
    // Whether a screen in the scene of this name can be drawn on; "" is always there.
    bool (*screen)(const std::string &name) = nullptr;
};

void dai_script_bind_ui(dai_script *s, const dai_script_ui_host &host);

#endif
