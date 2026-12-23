// The QuickJS side of the bench: behaviour.js against the same World.
#pragma once

namespace bench {

struct Script;
Script *script_load(const char *path);        // nullptr on failure (reported)
bool script_frame(Script *script, float dt);  // calls frame() for every object
void script_free(Script *script);

}  // namespace bench
