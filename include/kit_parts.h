/* The kit parts a script loads on first use (include/kit/loader.inl). A new part is one line
 * here; its `kit.<name> = ...` lines at the start of a line are what brings it in. */
#ifndef DAI_KIT_PARTS_H
#define DAI_KIT_PARTS_H

struct dai_kit_part { const char *file; const char *source; };

static const struct dai_kit_part DAI_KIT_PARTS[] = {
    { "kit/net.inl",
#include "kit/net.inl"
    },
    { "kit/held.inl",
#include "kit/held.inl"
    },
    { "kit/motion.inl",
#include "kit/motion.inl"
    },
    { "kit/swim.inl",
#include "kit/swim.inl"
    },
    { "kit/leak.inl",
#include "kit/leak.inl"
    },
    { "kit/camera.inl",
#include "kit/camera.inl"
    },
    { "kit/first_person.inl",
#include "kit/first_person.inl"
    },
    { "kit/figure.inl",
#include "kit/figure.inl"
    },
    { "kit/tentacle.inl",
#include "kit/tentacle.inl"
    },
    { "kit/melee.inl",
#include "kit/melee.inl"
    },
    { "kit/gun.inl",
#include "kit/gun.inl"
    },
    { "kit/cruise.inl",
#include "kit/cruise.inl"
    },
    { "kit/director.inl",
#include "kit/director.inl"
    },
    { "kit/clips.inl",
#include "kit/clips.inl"
    },
    { "kit/inventory.inl",
#include "kit/inventory.inl"
    },
    { "kit/use.inl",
#include "kit/use.inl"
    },
    { "kit/things.inl",
#include "kit/things.inl"
    },
    { "kit/power.inl",
#include "kit/power.inl"
    },
    { "kit/flashlight.inl",
#include "kit/flashlight.inl"
    },
    { "kit/eyes.inl",
#include "kit/eyes.inl"
    },
    { "kit/parts.inl",
#include "kit/parts.inl"
    },
    { "kit/cutscene.inl",
#include "kit/cutscene.inl"
    },
    { "kit/slime.inl",
#include "kit/slime.inl"
    },
    { "kit/decals.inl",
#include "kit/decals.inl"
    },
    { "kit/vehicle.inl",
#include "kit/vehicle.inl"
    },
    { "kit/ride.inl",
#include "kit/ride.inl"
    },
    { "kit/lift.inl",
#include "kit/lift.inl"
    },
    { "kit/gangway.inl",
#include "kit/gangway.inl"
    },
    { "kit/valve.inl",
#include "kit/valve.inl"
    },
    { "kit/captions.inl",
#include "kit/captions.inl"
    },
    { "kit/tunes.inl",
#include "kit/tunes.inl"
    },
    { "kit/story.inl",
#include "kit/story.inl"
    },
    { "kit/feel.inl",
#include "kit/feel.inl"
    },
    { "kit/settings.inl",
#include "kit/settings.inl"
    },
    { "kit/menu.inl",
#include "kit/menu.inl"
    },
    { "kit/game_menu.inl",
#include "kit/game_menu.inl"
    },
    { "kit/cad.inl",
#include "kit/cad.inl"
    },
    { "kit/destruction.inl",
#include "kit/destruction.inl"
    },
};

#endif /* DAI_KIT_PARTS_H */
