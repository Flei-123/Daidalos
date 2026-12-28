/*
 * JavaScript scripting, for the parts of a game that should not need a
 * compiler: UI layout, menu logic, tuning, tools.
 *
 * The engine embeds QuickJS (the only vendored dependency besides Jolt and
 * Aulos). TypeScript is not a separate feature - TS compiles to JS, and
 * build/web/daidalos.d.ts already describes the API, so `tsc` gives you type
 * checked UI scripts that this runtime executes.
 *
 * The point is HOT RELOAD: dai_script_reload re-runs a file without restarting
 * the game. Nothing in the simulation is scriptable on purpose - gameplay that
 * must survive a rollback belongs in the tick callback, in C, where it is
 * deterministic. Scripts drive presentation.
 */
#ifndef DAI_SCRIPT_H
#define DAI_SCRIPT_H

#include "daidalos.h"
#include "dai_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_script dai_script;

DAI_API dai_script *dai_script_create(char *err, size_t err_len);
DAI_API void        dai_script_destroy(dai_script *s);

/* Makes a UI available to scripts as the global `ui` object. */
DAI_API void dai_script_bind_ui(dai_script *s, dai_ui *ui);

/* The scene a script may touch, as the globals `scene` and `node`:
 *   scene.find("Crate")          -> node id as a number (or -1)
 *   node.getPos(id)              -> [x, y, z]
 *   node.setPos(id, x, y, z)     / node.getRot(id) -> [x,y,z,w] / node.setRot(id, x,y,z,w)
 * Ids travel as doubles - JS has one number type and a dai_node fits easily. */
/* `set_text` writes a node's Text component - the whole point of having one,
 * since a score that cannot change is a decoration. */
typedef struct dai_script_node_host {
    double   (*find)(const char *name, void *user);
    int      (*get_pos)(double id, double *xyz, void *user);
    void     (*set_pos)(double id, const double *xyz, void *user);
    int      (*get_rot)(double id, double *xyzw, void *user);
    void     (*set_rot)(double id, const double *xyzw, void *user);
    /* The node's Text component - the whole point of having one, since a
     * score that cannot change is a decoration. */
    void     (*set_text)(double id, const char *str, void *user);
    /* ---- the generic component bridge, APPENDED ------------------------
     * Every optional component a node can carry - camera, light, text,
     * image, and the rigidbody's settings - is a field of the node in the
     * document. Binding one function per field would be forty bindings and
     * a new one every time the editor grows a component; binding them BY
     * NAME is one function that never has to change again.
     *
     * Names read "component.property": "light.intensity", "camera.fov",
     * "text.value", "transform.scale". An unknown name is not an error - it
     * answers the fallback - because a script written for a newer editor
     * must degrade, not explode. */
    double   (*get_num)(double id, const char *prop, void *user);
    void     (*set_num)(double id, const char *prop, double v, void *user);
    int      (*get_vec)(double id, const char *prop, double *xyz, void *user);
    void     (*set_vec)(double id, const char *prop, const double *xyz, void *user);
    const char *(*get_str)(double id, const char *prop, void *user);
    void     (*set_str)(double id, const char *prop, const char *v, void *user);
    /* ---- SPAWN, the half a behaviour used to be missing -----------------
     * A behaviour has no `editor` on purpose - a game that can add arbitrary
     * nodes and save over the scene is a save game corrupter waiting for a
     * typo. But a game that cannot bring anything into the world at all is
     * not a game: a door needs a key to drop, a house that rebuilds itself
     * behind your back needs a room to exist that did not exist a second ago.
     *
     * So this is deliberately NOT editor.add(). The only thing a behaviour
     * may create is a COPY of something an author already placed:
     *
     *   scene.spawn(src, parent, "Name") -> the new subtree's root, -1 refused
     *   scene.destroy(id)                -> the node and its descendants
     *   scene.childCount(id) / scene.childAt(id, i) / scene.parent(id)
     *
     * The copy is deep - the node, its components, its whole subtree - and it
     * keeps the source's local transform unless the caller moves it. That
     * makes the source a prefab in the only sense that matters here: whatever
     * is correct about it (a wall's door hole, a collider, a script and its
     * tuned parameters) is correct about the copy, because it IS the copy.
     *
     * `parent` 0 means the document root; a parent inside the source subtree
     * is refused, or the copy would be its own child. `name` may be null to
     * keep the source's name - and two nodes may share a name, which is why
     * scene.find() answers the FIRST and a caller that spawns then renames is
     * the caller that stays sane. */
    double   (*spawn)(double src, double parent, const char *name, void *user);
    int      (*destroy)(double id, void *user);
    double   (*child_count)(double id, void *user);
    double   (*child_at)(double id, double index, void *user);
    double   (*parent_of)(double id, void *user);
    void    *user;
} dai_script_node_host;
DAI_API void dai_script_bind_nodes(dai_script *s, const dai_script_node_host *host);

/* What a TOOL needs and a behaviour must not have, as the global `editor`.
 *
 * A behaviour changes the world it was born into; a tool MAKES the world - it
 * adds nodes, deletes them, saves the scene and points the camera. That is a
 * different privilege, so it is a different binding: a game that runs scripts
 * for its menus never fills this struct in, and `editor` then does not exist
 * in its context at all.
 *
 * This is the surface the Jarvis bridge drives (see include/dai_bridge_host.inl):
 * everything an outside tool asks for goes through the same JS API a person
 * types into the script editor, rather than through a second private path that
 * would have its own undo behaviour and its own bugs.
 *
 *   var wall = editor.add("Wall");        -> node id, -1 when refused
 *   node.setVec(wall, "transform.scale", 1, 1.5, 0.5);
 *   editor.remove(wall);
 *   editor.begin("build a room"); ... editor.commit();   one undo step
 *   editor.undo() / editor.redo()         -> the new undo depth
 *   editor.count() / editor.at(i)         walk the document
 *   editor.select(wall)
 *   editor.setMaterial(wall, "materials/raufaser.daimat")
 *   editor.getMaterial(wall)              -> the path, "" when none
 *
 * The material is here rather than in the component table above because it is
 * a STACK on the node (dai_node_desc::materials, ';' separated) and because
 * pointing an object at a material is an editing action with an undo step,
 * not a property a behaviour tweaks per frame. Slot 0 is the object's own
 * surface, which is the one an outside tool means when it says "make this
 * wall the plaster material".
 *   editor.camera([4,2,6], [0,1,0], 55)   eye, target, vertical fov
 *   editor.save("scenes/room.daiscene")   -> true / false
 *   editor.shot("/tmp/room.png")          -> true / false
 *
 * Ids travel as doubles, exactly like the node binding above, so a Node from
 * scene.find() and one from editor.add() are the same kind of value.
 *
 * `add` and `remove` are one undo step each on their own; between begin and
 * commit they join the step that is open, which is what a script that builds a
 * whole room wants - one Ctrl-Z, not two hundred. */
typedef struct dai_script_editor_host {
    double (*add)(const char *name, double parent, void *user);
    int    (*remove)(double id, void *user);
    void   (*begin)(const char *label, void *user);
    void   (*commit)(void *user);
    int    (*undo)(void *user);
    int    (*redo)(void *user);
    double (*count)(void *user);
    double (*at)(double index, void *user);
    int    (*save)(const char *path, void *user);
    void   (*select)(double id, void *user);
    void   (*camera)(const double *eye, const double *target, double fov, void *user);
    int    (*shot)(const char *path, void *user);
    int    (*set_material)(double id, const char *path, void *user);
    const char *(*get_material)(double id, void *user);
    void  *user;
} dai_script_editor_host;
DAI_API void dai_script_bind_editor(dai_script *s, const dai_script_editor_host *host);

/* The animation player, as the global `anim` object. Same shape as the node
 * binding above: a struct of function pointers the host fills in, so this file
 * stays free of dai_anim.h and a game that has no animation simply does not
 * call bind.
 *
 *   anim.play("Run", 0.2)        fade in over 0.2 s; already playing = no-op
 *   anim.crossfade("Idle", 0.3)  the same call under the name you are thinking
 *   anim.restart("Punch", 0.05)  from the top, even if it is already current
 *   anim.stop(0.2)
 *   anim.speed = 1.5             a property, not a setter
 *   anim.time / anim.normalizedTime / anim.parameter
 *   anim.isPlaying("Run")        -> bool
 *   anim.current()               -> "Run"
 *   anim.weight("Idle")          -> 0..1
 *   anim.finished()              -> bool, for one-shot clips
 *   anim.onEvent("footstep", fn) fn(event, clip, time); one name may have many
 *   anim.onEvent(fn)             every event, whatever its name
 *
 * The host raises events with dai_script_anim_event - the C player calls back
 * on the C side, the host forwards, and QuickJS never sits inside the player's
 * update loop. */
typedef struct dai_script_anim_host {
    int    (*play)(const char *clip, double fade, void *user);
    int    (*restart)(const char *clip, double fade, double start, void *user);
    void   (*stop)(double fade, void *user);
    int    (*is_playing)(const char *clip, void *user);
    const char *(*current)(void *user);
    double (*weight)(const char *clip, void *user);
    int    (*finished)(void *user);
    double (*get_speed)(void *user);
    void   (*set_speed)(double v, void *user);
    double (*get_time)(void *user);
    void   (*set_time)(double v, void *user);
    double (*get_normalized)(void *user);
    double (*get_parameter)(void *user);
    void   (*set_parameter)(double v, void *user);
    void  *user;
} dai_script_anim_host;
DAI_API void dai_script_bind_anim(dai_script *s, const dai_script_anim_host *host);

/* Dispatches one animation event to whatever anim.onEvent registered. Safe to
 * call when nothing is bound and safe when a handler throws: the error is
 * counted like any other, and the frame carries on. */
DAI_API void dai_script_anim_event(dai_script *s, const char *event, const char *clip, double time);
/* What a behaviour needs that a UI script does not: the keyboard, and a body
 * to push. Bound separately from the node host so a game that runs scripts
 * for its menus never has to answer these.
 *
 *   input.key("w") / ("space") / ("left") / ("shift")   -> true while held
 *   body.getVel(id)              -> [x, y, z]
 *   body.drive(id, throttle, steer, brake, handbrake)
 *   body.vehicleState(id)        -> [speed, rpm, gear] or null
 *   body.setVel(id, x, y, z)
 *   body.impulse(id, x, y, z)
 *   body.grounded(id)            -> true when something is under it
 *
 * Key names are lower case, one per physical key: the letters and digits by
 * their character, and "space", "shift", "ctrl", "alt", "enter", "escape",
 * "tab", "left", "right", "up", "down". A name the host does not know is
 * false, never an error - a typo in a script must not stop the game.
 *
 * The frame length arrives as `state.dt`, which the host sets each frame with
 * dai_script_set_number; there is nothing to bind for that. */
typedef struct dai_script_play_host {
    int    (*key)(const char *name, void *user);
    int    (*get_vel)(double id, double *xyz, void *user);
    void   (*set_vel)(double id, const double *xyz, void *user);
    void   (*impulse)(double id, const double *xyz, void *user);
    int    (*grounded)(double id, void *user);
    /* How far the pointer moved THIS frame, in pixels, and which buttons are
     * down as a mask: 1 left, 2 right, 4 middle. A delta rather than a
     * position because that is what a look control wants, and because a
     * position would make every script do the same subtraction. */
    void   (*mouse)(double *dx, double *dy, int *buttons, void *user);
    void  *user;
    /* Vehicles. pedals: throttle, steer, brake, handbrake; state: m/s, rpm,
     * gear. Both answer 0 for a node that has no vehicle. */
    int    (*drive)(double id, const double *pedals, void *user);
    int    (*vehicle_state)(double id, double *out, void *user);
} dai_script_play_host;
DAI_API void dai_script_bind_play(dai_script *s, const dai_script_play_host *host);

/* Immediate mode UI for the GAME, as the global `gui`.
 *
 *   function frame() {
 *       gui.text(20, 20, "Score: " + score, 28, 0xFFFFFFFF);
 *       if (gui.button(20, 60, 160, 34, "Restart")) restart();
 *   }
 *
 * Coordinates are pixels from the top left of the view. This is the same
 * model dai_ui uses and the same one the editor is written in: a frame says
 * what should be on the screen, and nothing has to be deleted afterwards. A
 * retained tree would need creation, destruction and an owner for every
 * label - and the first bug it produces is a menu from the last game still
 * hanging there after a restart.
 *
 * The Text and Image COMPONENTS are the other half: they are for what is
 * always there, they are placed with a mouse, and they survive without a
 * script running. Use those for a HUD, this for anything conditional. */
typedef struct dai_script_gui_host {
    void (*text)(double x, double y, const char *utf8, double size, double rgba, void *user);
    void (*rect)(double x, double y, double w, double h, double rgba, void *user);
    void (*image)(double x, double y, double w, double h, const char *path, double rgba, void *user);
    /* Returns 1 on the frame the button is released over itself. */
    int  (*button)(double x, double y, double w, double h, const char *label, void *user);
    /* The view's size in pixels, so a script can lay out against the middle
     * or the right edge without being told how big the window is. */
    void (*size)(double *w, double *h, void *user);
    void *user;
    double (*text_width)(const char *utf8, double size, void *user);
    /* Where the calls above draw from now on: the node of a screen in the scene, by
     * name, "" the player's picture. Returns 0 when there is no such screen. */
    int    (*screen)(const char *name, void *user);
} dai_script_gui_host;
DAI_API void dai_script_bind_gui(dai_script *s, const dai_script_gui_host *host);


/* Sound from a behaviour, as the global `audio`. The names are EVENT names
 * from the Aulos bank, not file names: what a sound is made of belongs in the
 * bank, and a script that says "wing_hit" keeps working when that event grows
 * three samples and a pitch randomiser.
 *
 *   audio.play("wing_hit")                    -> handle (0 = nothing played)
 *   audio.play("wing_hit", 0.8, 1.2)          -> volume, pitch
 *   audio.play3d("horse_neigh", x, y, z)      -> positioned, same extras after
 *   audio.stop(handle)
 *   audio.listener(x, y, z, fwdX, fwdY, fwdZ) -> where the ears are
 *   audio.music("chase"[, intensity])         -> set started, layers on bar lines
 *   audio.intensity(x)                        -> 0..1, how tense it is
 *   audio.stinger("hit")                      -> one-shot on the next beat/bar
 *   audio.musicStop([fadeSeconds])
 *
 * Every entry point is optional: a host that binds nothing leaves `audio`
 * undefined, and a host that binds only `play` still answers play3d by
 * ignoring the position. A missing sound must never stop a game. */
typedef struct dai_script_audio_host {
    /* pos may be NULL for a 2D voice. Returns the instance handle. */
    double (*play)(const char *event, const double *pos, double volume, double pitch, void *user);
    void   (*stop)(double handle, void *user);
    void   (*listener)(const double *pos, const double *fwd, void *user);
    void  *user;
    /* Adaptive music, all optional. intensity is 0..1, changes land on the
     * next bar line. */
    double (*music)(const char *name, double intensity, void *user); /* 0 = unknown */
    void   (*intensity)(double value, void *user);
    double (*stinger)(const char *name, void *user);                 /* 0 = unknown */
    void   (*music_stop)(double fade_seconds, void *user);
} dai_script_audio_host;
DAI_API void dai_script_bind_audio(dai_script *s, const dai_script_audio_host *host);

/* The look of the picture from a behaviour, as the global `fx`.
 *
 *   fx.set({ vignette: 0.35, grain: 0.04, aberration: 0.002, scanlines: 0.1 })
 *   fx.set({ quality: "high", bloom: true, bloom_strength: 1.5, night_vision: 0.4 })
 *   fx.flash(1, 0.9, 0.2, 0.6)   -> colour + amount, THIS frame
 *   fx.off()
 *
 * The second line is dai_effects.h: every name there works here, with a string,
 * a number or true/false. Unknown names and values throw.
 *
 * set() keeps what it is not given, so a game can arm its look once in init()
 * and afterwards only touch the flash. The flash is what a hit feels like:
 * the host drives it down itself, because the renderer has no clock. */
typedef struct dai_script_fx_host {
    /* All values 0..1 unless noted; see dai_postfx in dai_render.h. A NULL
     * entry for any field means "leave it as it is". */
    void (*set)(const double *vignette, const double *grain, const double *aberration,
                const double *scanlines, void *user);
    void (*flash)(double r, double g, double b, double amount, void *user);
    void (*off)(void *user);
    /* One render effect by name ("quality" included). Returns 0 when name or
     * value is not understood. */
    int  (*effect)(const char *key, const char *value, void *user);
    void *user;
} dai_script_fx_host;
DAI_API void dai_script_bind_fx(dai_script *s, const dai_script_fx_host *host);

/* Everything a behaviour asks of the running game (save, win, hit stop, shake,
 * particles), as the one native `__game(name, text, ...numbers)`. The object
 * scripts use, `game`, is built on it in the prelude. Calls with more than one
 * number to answer go through `__game_list`, which returns an array or null. */
typedef struct dai_script_game_host {
    double (*call)(const char *name, const char *text, const double *values, int count, void *user);
    void *user;
    /* May be null. The array stays the host's and is read before the next call. */
    const double *(*list)(const char *name, const char *text, const double *values, int count,
                          int *size, void *user);
} dai_script_game_host;
DAI_API void dai_script_bind_game(dai_script *s, const dai_script_game_host *host);

/* Any host value scripts can read through `state.<name>`. */
DAI_API void dai_script_set_number(dai_script *s, const char *name, double value);
DAI_API void dai_script_set_string(dai_script *s, const char *name, const char *value);
DAI_API double dai_script_get_number(dai_script *s, const char *name, double fallback);

/* state.<name> as text. 1 when it exists and is not null.
 *
 * TRUNCATES silently when the buffer is too small, the way snprintf does - so
 * ask first if the value can be long. A bridge answer of a few kilobytes of
 * JSON cut off at a fixed 4096 is not an error anybody sees: it is a parse
 * failure in the CALLER, several seconds later, about a quote that is missing
 * at the end of the world. */
DAI_API int dai_script_get_string(dai_script *s, const char *name,
                                  char *out, size_t out_size);

/* How many bytes state.<name> needs INCLUDING the terminator, or 0 when it
 * does not exist. The pair of this and the call above is how a host reads a
 * value whose length it cannot know. */
DAI_API size_t dai_script_get_string_size(dai_script *s, const char *name);

DAI_API dai_result dai_script_eval(dai_script *s, const char *code, const char *name,
                                   char *err, size_t err_len);
DAI_API dai_result dai_script_load(dai_script *s, const char *path, char *err, size_t err_len);
/* Re-runs the last loaded file. Returns DAI_OK even if the file is broken -
 * check `err`: a UI script with a typo must not take the game down. */
DAI_API dai_result dai_script_reload(dai_script *s, char *err, size_t err_len);
/* Calls a global function taking no arguments, e.g. the per frame draw(). */
DAI_API dai_result dai_script_call(dai_script *s, const char *fn, char *err, size_t err_len);
/* 1 when the script has a function of that name. */
DAI_API int dai_script_defines(dai_script *s, const char *fn);

/* How many times a script error has been swallowed - a HUD can show it. */
DAI_API uint32_t dai_script_error_count(const dai_script *s);

typedef struct dai_script_include_host {
    char *(*read)(const char *path, size_t *len, void *user);
    void  (*release)(char *data, void *user);
    void  *user;
} dai_script_include_host;
DAI_API void dai_script_bind_include(dai_script *s, const dai_script_include_host *host);

/* read fills at most `cap` bytes and returns the length of the whole value,
 * which may be more than that; -1 for a key that is not there. */
typedef struct dai_script_store_host {
    int  (*read)(const char *key, char *out, size_t cap, void *user);
    int  (*write)(const char *key, const char *value, size_t len, void *user);
    int  (*remove)(const char *key, void *user);
    void *user;
} dai_script_store_host;
DAI_API void dai_script_bind_store(dai_script *s, const dai_script_store_host *host);

#ifdef __cplusplus
}
#endif

#endif /* DAI_SCRIPT_H */
