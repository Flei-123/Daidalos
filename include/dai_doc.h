/*
 * Daidalos scene document - the editor's source of truth.
 *
 * The running world is a *view*. This is the thing being edited.
 *
 * Why this layer exists at all: an editor that mutates the live world directly
 * can only undo what it can put back, and a destroyed physics body cannot be
 * brought back under the same handle. So "undo delete" ends up either broken or
 * missing. Unity and Godot solve it the same way - edit a document of plain
 * records with stable ids, then reconcile the runtime against it. Undo becomes
 * a property of the document, and it covers *everything* for free: delete,
 * rename, reparent, swap a material, change a collision shape.
 *
 *   dai_doc          plain data, stable ids, undo/redo. No physics, no renderer.
 *      |  dai_doc_sync_apply()      incremental, only touches what changed
 *      v
 *   dai_scene + dai_world           the live view. Handles here are disposable.
 *
 * A node id is stable for the lifetime of the document and is never reused,
 * even across delete + undo. Entity and body handles behind it are not - they
 * are recreated whenever the shape changes, and that is fine, because nothing
 * outside the sync layer stores them.
 *
 * Not modelled in version 1, deliberately: compound bodies (they are a runtime
 * merge result, see dai_body_merge) and joints. Both are on the roadmap; saying
 * so beats a half-serialised scene.
 */
#ifndef DAI_DOC_H
#define DAI_DOC_H

#include "dai_face.h"
#include "daidalos.h"
#include "dai_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_doc      dai_doc;
typedef struct dai_doc_sync dai_doc_sync;

/* Stable, never reused. 0 means "none" and doubles as the root parent. */
typedef uint32_t dai_node;
#define DAI_INVALID_NODE ((dai_node)0)
#define DAI_NODE_NAME_MAX 64

/* ---- one entry of the modifier stack ------------------------------------
 * The list of rules that turns a rough blockout into something worth looking
 * at. This is the shape the DOCUMENT holds an entry in - flat, fixed size and
 * without a pointer in it, because it lives inside dai_node_desc and the undo
 * stack is a memcpy of that struct.
 *
 * Every field is four bytes and there is no padding anywhere in here, which is
 * what keeps the whole-record memcmp in src/dai_doc.cpp honest: two nodes are
 * equal when their bytes are, and a hole full of stack rubbish would make two
 * identical stacks compare different.
 *
 * Zero means "the default" for every number, the same rule the rest of this
 * struct follows - the ONE reading of what a zero means is bevel_of() and its
 * four siblings in include/dai_modifier.h, and the inspector, the bridge, the
 * host and the tests all go through them.
 *
 * `smooth` and `relative` are the two flags, as their own ints rather than as
 * bits in a word: every other flag in dai_node_desc (hidden, trigger,
 * no_body) is an int, and a script says `modifier.0.smooth = 1` through the
 * same property machinery those use. DAI_MODF_* below are what they become on
 * the way into daimod::Mod, whose `flags` word is the geometry side's shape.
 */
#define DAI_MODIFIER_MAX 8
#define DAI_MODF_SMOOTH   0x1u
#define DAI_MODF_RELATIVE 0x2u
typedef struct dai_modifier {
    int      type;      /* dai_modifier_type, 0 = the slot is empty          */
    int      off;       /* 1 = switched off: the stack skips it entirely     */
    float    amount;    /* bevel width | solidify thickness | mirror weld, m */
    int      count;     /* bevel segments 1..4 | subdiv level 1..3 | copies  */
    float    angle;     /* bevel threshold deg | array degrees per copy      */
    int      axis;      /* mirror axis | array rotation axis, 0 X 1 Y 2 Z    */
    int      smooth;    /* subdivide: average the normals (DAI_MODF_SMOOTH)  */
    int      relative;  /* array: offset is a multiple of the bounding size
                           per axis rather than metres (DAI_MODF_RELATIVE)   */
    dai_vec3 offset;    /* array step                                        */
    float    param;     /* solidify shift -1..1                              */
} dai_modifier;         /* all fields 4 bytes: no padding, memcmp is honest  */

/* What `type` holds. The numbers are the file format, so they never move. */
typedef enum dai_modifier_type {
    DAI_MOD_NONE = 0,
    DAI_MOD_BEVEL,
    DAI_MOD_SUBDIVIDE,
    DAI_MOD_SOLIDIFY,
    DAI_MOD_ARRAY,
    DAI_MOD_MIRROR,
    DAI_MOD_TYPE_COUNT
} dai_modifier_type;

/* What light.bake does with a node (docs/LIGHTING.md). */
typedef enum dai_bake {
    DAI_BAKE_AUTO = 0,          /* a map for what stands still and is not too
                                   finely built, probes for the rest            */
    DAI_BAKE_MAP,               /* always a light map                           */
    DAI_BAKE_PROBES,            /* blocks and reflects, is lit by the probes    */
    DAI_BAKE_OFF                /* no part of it: neither blocks nor reflects   */
} dai_bake;

/* One node, entirely by value: a snapshot is a memcpy, which is what makes the
 * undo stack generic instead of one command class per property. */
typedef struct dai_node_desc {
    char     name[DAI_NODE_NAME_MAX];
    char     tag[32];           /* free form, like Unity's tag - "Player", "Enemy" */
    dai_node parent;            /* 0 = root                                     */

    /* transform, local to the parent */
    dai_vec3 position;
    dai_quat rotation;
    dai_vec3 scale;             /* scales the collision shape too, not just the
                                   mesh - a box you scaled in the editor must
                                   collide the way it looks                     */

    /* physics */
    int      shape;             /* dai_shape, no compound in v1                 */
    int      motion;            /* dai_motion                                   */
    dai_vec3 half_extent;
    int      trigger;           /* 1 = collider reports overlaps, blocks nothing.
                                   This is what Unity's "Is Trigger" is: the
                                   collider exists, the collision does not.    */
    dai_vec3 collider_center;   /* offset of the shape from the transform       */
    float    density;           /* 0 -> engine default                          */
    float    friction;          /* static; 0 -> engine default                  */
    float    friction_kinetic;  /* 0 -> same as static                          */
    float    friction_rolling;  /* 0 -> none                                    */
    char     surface[16];       /* "" or a dai_surface_preset name, which then
                                   decides all friction values and tyre grip   */
    dai_vec3 torque;            /* lasting torque, N*m in world space           */
    float    restitution;
    int      no_sleeping;
    /* Unity's Constraints, as a dai_freeze mask. A frozen axis is one the
     * SOLVER may not change - a script that sets the transform still moves
     * the object. 0 = nothing frozen, which is what every scene written
     * before this field existed means. */
    uint32_t freeze;
    int      no_body;           /* 1 = pure transform/graphics node, no rigid
                                   body. Groups and markers need this. Such a
                                   node still RENDERS - rendering is not part
                                   of physics.                                   */
    int      no_collider;       /* 1 = nothing can hit this (the shape stays as
                                   the rigidbody's volume, as a sensor).        */
    int      no_rigidbody;      /* 1 = a collider with nothing driving it: the
                                   body is static whatever `motion` says.       */
    char     script[512];       /* JS behaviours, ';' separated - several stack
                                   the way Unity stacks script components. Was
                                   96 bytes, which two scripts plus their
                                   assigned references already overflowed.     */

    /* ---- optional components ------------------------------------------
     * Each is off at its zero value, so an old scene file that never heard
     * of them loads unchanged - the text format only writes what differs
     * from the default. */
    int      camera;            /* 0 = none, 1 = perspective, 2 = orthographic.
                                   THIS is the 2D/3D switch: an orthographic
                                   camera with the world laid out on XY is a
                                   2D game, and nothing else about the engine
                                   has to change.                              */
    float    camera_fov;        /* perspective: degrees, 0 -> 60                */
    float    camera_size;       /* orthographic: half the visible height in
                                   world units, 0 -> 5                         */
    float    camera_shift;      /* moves the picture up behind the lens, in halves
                                 * of its height: a high horizon, upright walls */
    float    camera_near;       /* clip planes in metres, 0 -> 0.02 and 5000    */
    float    camera_far;
    char     camera_effects[192];   /* what dai_effects_parse() reads, e.g.
                                   "quality=high occlusion=gtao"; empty = none */
    int      light;             /* 0 = none, 1 = point, 2 = spot, 3 = sun,
                                   4 = area: a rectangle that shines along -Z   */
    dai_vec3 light_color;       /* 0,0,0 -> white                               */
    float    light_range;       /* metres, 0 -> 10                              */
    float    light_intensity;   /* 0 -> 1                                       */
    float    light_cone;        /* spot: half angle in degrees, 0 -> 30         */
    float    light_width;       /* area: metres along X and Y, 0 -> 1           */
    float    light_height;
    int      light_unmirrored;  /* area: 1 = surfaces do not reflect it         */
    int      light_bake;        /* 1 = light.bake puts all of its light into the
                                   map; 0 = only what bounces, so it may still
                                   be switched or moved while the game runs     */
    char     environment[256];  /* what dai_environment_parse() reads; the first
                                   node that has one speaks for the scene       */
    char     part[96];          /* a scene file that loads under this node while
                                   the game runs (docs/STREAMING.md)            */
    float    part_reach;        /* metres: load while the player is this near,
                                   0 = only when a behaviour asks               */
    dai_vec3 reflection_box;    /* metres, 0 = none: what is inside reflects a
                                   picture taken from here (docs/LIGHTING.md)   */
    int      sprite;            /* 1 = draw as a flat quad facing +Z (2D), the
                                   texture comes from `asset`                   */
    dai_vec3 sprite_size;       /* world units, 0 -> 1x1                        */
    /* ---- Text: the game's own UI ---------------------------------------
     * On screen, not in the world. A node with one draws a label in the Game
     * view and in the exported game, anchored to a corner of the picture
     * rather than to a place in the scene - which is what a score, a timer or
     * a "press any key" is.
     *
     * `text` holds either the words or a KEY: a leading '@' means look it up
     * in the project's string table (see dai_strings.h). Both spellings work
     * everywhere, so a label starts as "Score" and becomes "@hud.score" the
     * day a second language exists, without anything else changing. */
    int      text_on;           /* 1 = this node draws a label                  */
    char     text[192];         /* the words, or "@key"                         */
    float    text_size;         /* pixels, 0 -> 24                              */
    dai_vec3 text_color;        /* 0,0,0 -> white, the same "unset" rule as the
                                   light colour                                */
    int      text_anchor;       /* 0..8, reading order: 0 top left, 4 centre,
                                   8 bottom right. An anchor rather than a
                                   position because the picture changes size
                                   and a score pinned to 1920 is off screen on
                                   a 1280 window.                              */
    float    text_x, text_y;    /* pixels from the anchor, + is right and down  */
    /* The typeface, as a project path to a .ttf. Empty means the editor's own
     * UI font - a label has to draw on the day it is added, before anyone has
     * gone looking for a font file. */
    char     text_font[96];
    /* The box the text lives in, in pixels. 0,0 means "as wide as the words",
     * which is what a score wants; a real width is what a subtitle wants,
     * because a line that runs off the screen is not a subtitle.
     *
     * With a box, the text WRAPS at its width. With `text_autosize` on, it
     * also shrinks until it fits the height - the thing every UI toolkit
     * eventually grows, because a translated string is never the length the
     * layout was drawn for. German is famously a third longer than English,
     * and the box does not get bigger when it is. */
    float    text_w, text_h;
    int      text_autosize;     /* 1 = shrink to fit the box                 */
    /* How the LINES sit inside the block, which is not the same question as
     * where the block sits on screen. A subtitle is anchored bottom centre
     * and its lines are centred; a stat list is anchored top right and its
     * lines are left aligned. One field could not say both.
     * 0 follow the anchor (what it always did), 1 left, 2 centre, 3 right. */
    int      text_align;

    /* ---- Image: the game's UI, in pictures --------------------------------
     * A screen space sprite, anchored exactly like Text. `image` is a project
     * path to a .png; `image_w/h` is its size in pixels (0 = the file's own).
     *
     * This is what the old `sprite` flag was supposed to be. It set a bit that
     * NOTHING read - not the sync layer, not the scene, not the renderer -
     * so a Sprite component was a checkbox with no effect for as long as it
     * has existed. */
    int      image_on;
    char     image[96];
    float    image_w, image_h;
    dai_vec3 image_color;       /* tint, 0,0,0 -> white                      */
    int      image_anchor;      /* same 3x3 grid as the text                 */
    float    image_x, image_y;

    /* ---- Button: the Image/Text that answers the pointer ------------------
     * A Button IS the Image (its background) and the Text (its label) on the
     * same node, plus the one thing they lack: a reaction. It brightens under
     * the pointer, darkens while held, and calls the node's script when it is
     * let go INSIDE - let go outside is a cancelled click, which is what every
     * toolkit does and what people do without thinking about it.
     *
     * `button_action` names the function to call; empty means `onClick`. The
     * rectangle is the Image's when there is one, otherwise the text block's -
     * a label with no background is still a button, it just has no frame. */
    /* Components that are THERE but switched OFF. Removing one and turning
     * one off are two different things, and the document only ever had the
     * first: no_collider meant both, so the tick box in the header and the
     * Remove entry in its menu were two names for one bit - and turning a
     * collider off made its whole section vanish.
     *
     * Bit 0 the collider, bit 1 the rigidbody. */
    /* The hierarchy row is collapsed. Editor state, kept in the SCENE file -
     * Godot does the same, and for the same reason: it belongs to this scene,
     * not to the machine. Held in memory only, it was gone on restart and a
     * tidy tree had to be tidied again every morning. */
    int      ui_folded;

    uint32_t disabled_comps;
#define DAI_COMP_COLLIDER   0x1u
#define DAI_COMP_RIGIDBODY  0x2u

    int      button_on;
    dai_vec3 button_hover;      /* tint under the pointer, 0,0,0 -> automatic */
    dai_vec3 button_press;      /* tint while held,        0,0,0 -> automatic */
    char     button_action[64];

    char     audio_event[64];   /* AudioSource: event name in the sound bank    */
    int      audio_bus;         /* 0 master, 1 music, 2 sfx, 3 ui               */
    float    audio_volume;      /* 0 -> 1                                       */
    int      audio_loop;
    int      audio_autoplay;    /* 1 = starts with the scene                    */

    /* reverb zone: a box in which the effects bus answers, see docs/SOUND.md */
    int      reverb;
    dai_vec3 reverb_size;       /* m, the whole box                             */
    float    reverb_decay;      /* seconds                                      */
    float    reverb_level;      /* how much of the effects bus goes in          */
    float    reverb_fade;       /* m outside the box until it is gone           */

    /* graphics */
    uint32_t mesh;              /* 0xFFFFFFFF -> derive from shape              */
    /* The material STACK, Unity's "Materials" array on a MeshRenderer: one
     * row per slot, first slot is the object's base colour + texture. Stored
     * ';'-separated like the scripts. */
    char     materials[256];
    /* Asset reference BY PATH - "models/crate.glb". The path is the identity
     * (see Mnemosyne), a bare index would point somewhere else on the next
     * run. When set it wins over `mesh`; how a path becomes a mesh is the
     * sync layer's resolver, so the document stays engine free. */
    char     asset[96];
    /* Prefab reference BY PATH, relative to the scene file. A node with one is
     * the ROOT of an instance: its children come from that file and are not
     * written into this scene, so a hundred crates cost a hundred lines and
     * fixing the crate fixes all hundred. Editing an instance's children is
     * not a thing yet - there is nowhere to record the override, so a reload
     * would silently discard it. */
    char     prefab[96];
    /* Half size of the DRAWN mesh, in the node's own units. {0,0,0} means
     * "the same as the collider", which is what every scene written before
     * this field existed means, and what a freshly made box means.
     *
     * It exists because a collider is not a model. Resizing a Box Collider in
     * Unity does not resize the cube - it resizes what the cube can hit - and
     * an editor where the two are the same value has no way to say "this crate
     * is 2 m wide and its collision box is 1.9 m so it slides through doors". */
    dai_vec3 render_extent;
    dai_vec3 color;             /* 0,0,0 -> stable colour from the id           */
    float    roughness;         /* 0 -> 1 (matte)                               */
    float    emissive;
    uint32_t render_flags;      /* dai_render_flags                             */
    int      bake;              /* dai_bake: its part in baked light            */
    int      unseen_by_player;  /* mirrors, screens, water and lamps see it, the
                                   player's camera does not: a body in first person */
    int      hidden;            /* the RENDERER is off: the object still
                                   exists, still collides, still runs its
                                   scripts. This is Unity's MeshRenderer
                                   checkbox, not the object's.                */
    int      disabled;          /* the OBJECT is off: nothing is drawn, no
                                   body, no scripts. Unity's checkbox next to
                                   the name. Sharing one flag with `hidden` is
                                   what made "activate the camera" switch the
                                   mesh renderer on.                          */

    /* ---- Blockout: the shapes a room is built out of ----------------------
     * A blockout node is not a mesh in the project folder - it is the RECIPE
     * for one. The fields below are what a wall, a stair or a doorway is made
     * of; the mesh is derived from them, rebuilt whenever one of them moves,
     * and never written back into the scene file. That is the whole point:
     * "this wall is 30 cm thick" survives in a form somebody can still edit
     * six months later, and a mesh baked into the scene does not.
     *
     * Sizes are FULL sizes in metres, not half extents - a door is 0.9 m wide,
     * and an artist made to type 0.45 will type 0.9 anyway. Zero means "the
     * default", the same rule every other optional component here follows, so
     * a scene written before these fields existed loads unchanged.
     *
     * What the numbers mean is in include/dai_blockout.h and docs/BLOCKOUT.md;
     * the property names a behaviour or the Jarvis bridge uses are in
     * include/dai_blockout_props.inl. */
    int      blockout;          /* dai_blockout_kind, 0 = not a blockout node */
    dai_vec3 blockout_size;     /* full size in metres, 0,0,0 -> 1,1,1        */
    int      blockout_segments; /* round shapes: sides around, 0 -> 16        */
    int      blockout_steps;    /* stairs: how many, 0 -> 8                   */
    float    blockout_thickness;/* arch: ring thickness in metres, 0 -> a
                                   fifth of the smaller of rise and span      */
    dai_vec3 blockout_pivot;    /* -1..1 per axis: where the node origin sits
                                   inside the shape's own box. 0 = the centre,
                                   -1 = the min face. A wall is built from the
                                   floor up, so its pivot Y is -1.            */
    /* The CSG node. Its blockout CHILDREN are combined in hierarchy order,
     * first child first, and the result is drawn on THIS node - which is why
     * the children stop drawing themselves the moment the parent has an
     * operation. A door hole is a Box child under a subtract node, and moving
     * that child with the ordinary gizmo moves the hole. */
    int      csg;               /* dai_csg_op, 0 = not a CSG node             */
    /* ---- The modifier stack ----------------------------------------------
     * Detail on a blockout does not come from placed vertices, it comes from
     * a short list of RULES that are re-run whenever the rough shape moves:
     * break the edges, divide the faces, give the plane a thickness, repeat
     * it, mirror it. That list is DATA on the node - so it is in the scene
     * file, it rides the same undo step as every other field, and the mesh it
     * produces stays derived and is never written back.
     *
     * `modifier_count` is how many of the eight slots are in use; the entries
     * are run in order, first entry first, and the ORDER is part of the
     * result: an array of a bevelled step is nine bevelled steps, a bevel of
     * an arrayed step is one long bevel down the joins.
     *
     * What each field means is include/dai_modifier.h; the names a script or
     * the bridge uses are include/dai_blockout_props.inl; the scene lines are
     * `modcount` and `mod` in src/dai_doc_text.cpp. */
    int          modifier_count;              /* 0..DAI_MODIFIER_MAX          */
    dai_modifier modifiers[DAI_MODIFIER_MAX];
    /* ---- DoorSocket: where the next room may be joined on -----------------
     * A marked opening: where it is, which way it faces, and how big it is.
     * The room generator that comes later docks against these, and until then
     * it is the thing that makes a doorway visible in the viewport as more
     * than a hole - see dai_blockout_draw_sockets in the editor UI. */
    int      door_socket;       /* 1 = this node carries one                  */
    dai_vec3 door_offset;       /* where it sits, in the node's own space     */
    dai_vec3 door_normal;       /* which way the door faces, 0,0,0 -> +Z      */
    float    door_width;        /* metres, 0 -> 0.9                           */
    float    door_height;       /* metres, 0 -> 2.0                           */

    uint32_t user_data;

    /* ---- Vehicle: on the chassis, which needs a dynamic rigidbody. Its
     * direct children with `wheel` set are the wheels. 0 = default, see
     * dai_vehicle_desc. */
    int      vehicle;
    float    engine_torque;
    float    brake_torque;
    float    suspension_travel;
    float    suspension_frequency;
    float    suspension_damping;
    float    anti_roll;
    float    tire_grip;
    float    tire_slide;
    int      anti_lock;
    int      traction;

    /* ---- Wheel: placed where it rests. It has no rigidbody of its own; in
     * play it moves, steers and rolls with the vehicle. */
    int      wheel;
    float    wheel_radius;      /* 0 -> from the node's size */
    float    wheel_width;       /* 0 -> from the node's size */
    float    wheel_steer;       /* degrees, 0 = not steered  */
    int      wheel_driven;
    int      wheel_handbrake;

    /* ---- Terrain, Water, Scatter: the land (docs/LAND.md). A node with one of
     * them shows nothing else and has no body of its own. The numbers have real
     * defaults (dai_node_desc_default), so 0 means 0 unless noted. */

    /* The first enabled terrain node counts. The node stands in the middle of
     * the ground; its rotation and scale do nothing. `materials` names the
     * layers ("terrain.layers" in one go): 0 flat ground, 1 steep rock, 2 shore,
     * 3 patches. `friction` and `surface` are those of the ground. */
    int      terrain;
    char     terrain_heights[96];   /* under assets/: a grey .png, best with 16
                                       bit, or .r32, square rows of floats       */
    float    terrain_size;          /* metres per side, 0 -> 1 m per sample      */
    float    terrain_low;           /* .png: metres above the node of black ...  */
    float    terrain_high;          /* ... and of white. A .r32 holds metres     */
    char     terrain_weights[96];   /* .png, RGBA = layers 0..3; "" -> by slope,
                                       height above the water and chance         */
    float    terrain_detail;        /* metres drawn at full detail, 0 -> auto    */
    float    terrain_rock_from;     /* degrees of slope at which rock begins ... */
    float    terrain_rock_full;     /* ... and is all; both 0 -> 35 and 51       */
    /* dai_ground.h, which also says what 0 means here. */
    float    terrain_relief;
    float    terrain_stains;
    float    terrain_ledge;
    float    terrain_growth;
    float    terrain_growth_to;     /* world height                              */
    float    terrain_snow;
    dai_vec3 terrain_snow_color;
    float    terrain_snow_from;     /* world height                              */
    float    terrain_snow_full;
    float    terrain_low_snow;

    /* The first enabled water node counts. Its height is the water level. */
    int      water;
    dai_vec3 water_size;            /* x and z in metres, 0 -> all of the terrain */
    dai_vec3 water_color;           /* linear, at the shore                      */
    dai_vec3 water_deep_color;
    float    water_deep_at;         /* metres of depth that reach the deep colour */
    float    water_shore_fade;      /* metres of depth over which it fades in    */
    float    water_wave_size;       /* metres per repeat                         */
    float    water_wave_strength;   /* 0 = a mirror                              */
    dai_vec3 water_flow;            /* metres per second, x and z                */
    float    water_gusts;           /* 0..1, wind roughens it in patches          */
    float    water_sea_height;      /* metres, trough to crest of the higher waves, 0 = a level lake */
    float    water_sea_length;      /* metres from crest to crest, 0 -> by the height */

    /* Many copies of the model in `asset`: from a file of places, or by rule on
     * the terrain (without one on the node's own height). */
    int      scatter;
    char     scatter_places[96];    /* under assets/: lines "x y z yaw scale width
                                       lean_x lean_z", see docs/LAND.md          */
    float    scatter_density;       /* by rule: copies per hectare (100 x 100 m) */
    dai_vec3 scatter_size;          /* x and z around the node, 0 -> all of the terrain */
    float    scatter_slope;         /* degrees, not on steeper ground            */
    float    scatter_low;           /* world height, not below ...               */
    float    scatter_high;          /* ... and not above; low == high -> anywhere */
    float    scatter_smallest;      /* size factors, by chance between the two   */
    float    scatter_largest;
    float    scatter_tint;          /* 0..1, how much brightness differs         */
    int      scatter_seed;
    float    scatter_far;           /* metres from which a copy is a flat
                                       picture, 0 -> by its size in the picture  */

    /* ---- Sky, Air: what is above and between the land (dai_sky.h, dai_air.h).
     * The first enabled one of each counts. Both move with the time of the
     * simulation. */

    /* Colours are lists of "up:r,g,b" with ; between them: the sine of the height
     * above the horizon, rising, and the radiance there. A photographed sky of
     * the environment wins over it. */
    int      sky;
    char     sky_sunward[256];      /* where the horizon is brightest, "" -> from
                                       fog_color up to sky of the environment    */
    char     sky_away[256];         /* everywhere else, "" -> the same           */
    dai_vec3 sky_toward;            /* where that place is, 0 -> below the sun   */
    float    sky_glow_begins;       /* degrees beside it, 0 -> 37                */
    float    sky_glow_full;         /* 0 -> 4                                    */
    float    sky_clouds;            /* 0..1, streaks                             */
    float    sky_heaps;             /* 0..1, heaped clouds: cloud_low is their
                                       shaded side, cloud_high the sunlit one    */
    dai_vec3 sky_cloud_low;         /* radiance of clouds near the horizon ...   */
    float    sky_cloud_low_up;      /* ... below this sine of the height         */
    dai_vec3 sky_cloud_high;
    float    sky_cloud_high_up;     /* 0 -> 0.31                                 */
    dai_vec3 sky_cloud_drift;       /* x and z per second, 1 = the clouds' height */
    float    sky_cloud_change;      /* per second, how fast they change shape    */
    float    sky_stars;
    float    sky_stars_up;          /* they begin at this sine of the height     */

    /* The node's height is where the environment's ground_fog begins. */
    int      air;
    float    air_haze;              /* per metre at height 0                     */
    float    air_haze_height;       /* metres, 0 -> 1200                         */
    dai_vec3 air_haze_color;
    dai_vec3 air_sunward_color;     /* the same towards the sun, 0 -> one colour */
    dai_vec3 air_toward;            /* where that is, 0 -> below the sun         */
    float    air_banks;             /* 0..1, how much the fog lies in patches    */
    float    air_bank_size;         /* metres, 0 -> 80                           */
    dai_vec3 air_drift;             /* metres per second, x and z                */

    /* The weather of the whole scene behind one number (docs/SEA.md): waves, wind,
     * rain, clouds and spray follow `strength`. The others say what 1 means. */
    int      storm;
    float    storm_strength;        /* 0 calm .. 1 hurricane                     */
    dai_vec3 storm_wind;            /* metres per second, x and z                */
    float    storm_rain;            /* 0..1, see dai_weather.h                   */
    float    storm_fog;             /* density per metre on top of the environment's */
    float    storm_lightning;       /* strikes per minute                        */
    float    storm_spray;           /* how much flies where waves hit, 1 = as in nature */
    int      storm_seed;            /* another number, other lightning           */
    dai_vec3 storm_strike;          /* x and z: struck there each time it changes */

    /* ---- Glow: the node's model is edge-lit glass (dai_glow.h). Its solid parts
     * glow, its transparent ones carry light at their bevels, and two lamps take
     * the light into the scene. The model is a flat plate that faces +z. */
    int      glow;
    float    glow_brightness;       /* of all three                              */
    dai_vec3 glow_body;             /* linear colour far from any edge           */
    dai_vec3 glow_edge;             /* and at the outline; also of the lamps     */
    float    glow_reach;            /* metres the edge shines in, 0 -> 3 % of it */
    float    glow_sheet;            /* metres, height of the sheets it is made of */
    float    glow_rim;              /* share of the brightness at the bevels     */
    float    glow_front;            /* the lamps, times brighter than the glass  */
    float    glow_back;
    float    glow_size;             /* metres, side of a lamp, 0 -> the plate's  */
    float    glow_range;            /* metres the lamps reach                    */

    /* ---- Emitter: the node lets go of particles, along its own +y. Numbers to begin
     * with: dai_emitter_presets.h. Lengths are metres, times seconds. */
    int      emitter;
    char     emitter_look[32];      /* smoke, flame, spark, flake or dot         */
    dai_vec3 emitter_box;           /* full size of the space they start in      */
    float    emitter_rate;          /* per second                                */
    int      emitter_burst;         /* at once, whenever it is switched on       */
    float    emitter_life;
    float    emitter_life_jitter;   /* 0..1, share by which they differ          */
    float    emitter_speed;         /* when they start                           */
    float    emitter_speed_jitter;
    float    emitter_spread;        /* degrees around +y                         */
    float    emitter_gravity;       /* 1 = falls like a stone, below 0 it rises  */
    float    emitter_drag;          /* 1/s, how fast the wind takes them along   */
    dai_vec3 emitter_wind;          /* m/s, in the world                         */
    float    emitter_turbulence;    /* m/s, eddies in it                         */
    float    emitter_eddy;          /* their size                                */
    float    emitter_size_start;
    float    emitter_size_end;
    dai_vec3 emitter_color_start;   /* what they reflect, or shine in            */
    dai_vec3 emitter_color_end;
    float    emitter_alpha_start;
    float    emitter_alpha_end;
    float    emitter_fade_in;       /* share of the life until alpha is reached  */
    float    emitter_glow;          /* flame, spark, dot: times brighter         */
    float    emitter_spin;          /* rad/s, up to                              */
    float    emitter_stretch;       /* seconds of its way each is drawn out over */
    float    emitter_softness;      /* in front of a surface over which it fades */
    int      emitter_collide;
    float    emitter_bounce;        /* 0..1, share of the speed an impact leaves */
    float    emitter_warmup;        /* seconds it has been going when a run begins */
    int      emitter_seed;

    /* A lamp that burns: 0 steady .. 1 nearly goes out. A function of time and node,
     * so every run and every picture of a film sees the same fire. */
    float    light_flicker;
    /* Touches (docs/TOUCH.md): what this is made of ("" = read from material and
     * name), and how loud and how much it throws when touched, 0 = not at all. */
    char     touch_material[16];
    float    touch_sound;
    float    touch_effect;

    /* A string of lights (docs/LIGHT_STRINGS.md), in the node's own space. */
    int      lights;
    char     lights_points[768];    /* "x,y,z x,y,z | ..." : runs of hooks       */
    float    lights_ring;           /* > 0: a circle of this radius instead      */
    float    lights_sag;            /* metres a span hangs through               */
    float    lights_spacing;        /* metres between bulbs                      */
    float    lights_size;           /* half width of a bulb                      */
    dai_vec3 lights_color;
    float    lights_brightness;
    float    lights_broken;         /* 0..1, share of dead bulbs                 */
    float    lights_flicker;        /* 0 steady .. 1                             */
    float    lights_lit;            /* 0..1, share switched on, from the start   */
    int      lights_lamps;          /* real lamps along it                       */
    float    lights_range;          /* of those lamps                            */

    /* Dirty ground (docs/DIRT.md): along a way or over the node's size, laid on
     * whatever is solid below. The shares are 0..1. */
    int      dirt;
    char     dirt_points[512];      /* "x,z x,z ...", node space; "" = the area  */
    dai_vec3 dirt_size;             /* area: x by z metres                       */
    float    dirt_width;            /* of the way                                */
    float    dirt_mud, dirt_puddles, dirt_ruts, dirt_snow;
    float    dirt_litter;           /* pieces per square metre                   */
    int      dirt_seed;

    /* A swarm (docs/SWARM.md): copies of the node's model that walk to a goal. */
    int      swarm;
    int      swarm_count;
    char     swarm_target[64];      /* a node, or "camera"                       */
    dai_vec3 swarm_area;            /* where they start: x by z around the node  */
    float    swarm_speed, swarm_spacing, swarm_stop;
    char     swarm_clip[32], swarm_idle[32];
    int      swarm_seed;
    int      light_shadow;          /* point: 1 = throws shadows, too            */

    /* ---- Screen: the node shows a live picture (docs/SCREENS.md) and, on top of it,
     * the Text and Image components of the nodes below it. */
    int      screen;
    char     screen_material[64];   /* of the model, empty = all of it           */
    int      screen_mirror;         /* 1 = a flat mirror: source, width, fps, tube
                                       and UI do not count                      */
    char     screen_source[64];     /* a node: what a camera sees, or the thing
                                       itself; empty = `background`              */
    int      screen_width;          /* pixels of the picture                     */
    int      screen_height;
    float    screen_fps;            /* pictures per second, 0 = every frame's    */
    float    screen_brightness;
    float    screen_tube;           /* 0..1, how much of a picture tube it is    */
    dai_vec3 screen_background;     /* 0..1, behind a thing or where nothing is  */

    /* ---- Float: the node's body floats on the water (docs/MOVING.md). ---- */
    int      float_enabled;
    float    float_buoyancy;        /* spring towards the water, 1/s^2           */
    float    float_damping;         /* 1/s                                       */
    float    float_draft;           /* part of its height below the surface      */
    /* ---- Water under the surface and rooms that flood (docs/DIVING.md). ----
     * clarity, motes and caustics hold for the node `water` and for rooms. */
    float    water_clarity;         /* metres one can see under water            */
    float    water_motes;           /* 0..1, specks drifting in it               */
    float    water_caustics;        /* 0..1, dancing light on what is below      */
    dai_vec3 room_size;             /* metres around the node; all > 0 = a room  */
    float    room_water;            /* metres of water above its floor at start  */
    char     opening_a[64];         /* name of a room; set = a door, hatch, leak */
    char     opening_b[64];         /* the other room; empty = the open water    */
    dai_vec3 opening_size;          /* width and height, around the node         */
    float    opening_open;          /* 0 shut and tight .. 1                     */
    float    opening_holds;         /* newtons of water that keep it from moving */
    char     pump_from[64];         /* room it drains; needs power               */
    char     pump_to[64];           /* room it fills; empty = away               */
    float    pump_rate;             /* m^3 per second                            */
    /* ---- Power grid (docs/POWER.md). A node with a supply or a feed is on the
     * grid, every other one is always powered. Watts, seconds. ---------------- */
    char     power_from[64];        /* name of the node that feeds this one      */
    float    power_supply;          /* a generator: what it can give             */
    float    power_fuse;            /* a fuse: what it carries before it trips   */
    float    power_load;            /* a consumer: what it takes                 */
    int      power_off;             /* 1 = switched off                          */
    float    power_battery;         /* how long it lasts without the feed        */
    int      power_emergency;       /* 1 = works only while the feed is gone     */
    float    power_delay;           /* goes dark this long after the feed did    */
    float    power_start;           /* flickers this long when it comes back     */

    /* A special way for figures (docs/FIGURES.md). */
    char     way_kind[16];          /* "ladder", "vent", ...; empty = none       */
    char     way_points[256];       /* "x y z, x y z, ..." about the node        */
    float    way_height;            /* room inside; 0 = anybody fits             */
    char     way_lift[64];          /* kind "lift": name of the lift node        */
    int      way_oneway;            /* 1 = only from the first point to the last */

    char     light_group[32];       /* lamps and glowing things that are baked
                                       and dimmed together; empty = power_from   */
    float    light_pattern;         /* spot: 0..1 how much of the glass pattern  */
    /* What has happened to the glass of the node (docs/GLASS.md), 0..1 each. */
    float    glass_cracks, glass_drops;

    /* Slime (docs/SLIME.md): a thick mass in a pipe or on a wall. */
    int      slime;
    char     slime_shape[16];       /* "pipe" or "wall"                          */
    dai_vec3 slime_size;            /* metres: inner width, height, depth of runs */
    float    slime_level;           /* 0..1 of the height it reaches             */
    float    slime_travel;          /* metres the mass has moved on              */
    float    slime_speed;           /* metres a second it moves by itself        */
    float    slime_thickness;       /* 0 like oil .. 1 like tar                  */
    float    slime_bubbles, slime_strands;      /* 0..1                          */
    float    slime_fall;            /* metres that drops fall below a wall       */
    dai_vec3 slime_color;
    float    slime_roughness;
    float    slime_transparency;    /* 0..1; the colour is then what light keeps on
                                     * its way through the whole mass            */
    dai_vec3 slime_glow;            /* light its valleys give off, 1 = white      */
    int      slime_seed;

    /* A decal (docs/DECALS.md): the node's `material` laid on what is behind it. */
    int      decal;
    dai_vec3 decal_size;            /* metres: width, height, how deep it reaches */
    dai_vec3 decal_color;           /* times that of the material                */
    float    decal_opacity;         /* 0..1                                      */

    /* The face of a model that has one (docs/PEOPLE.md). */
    float    face_channels[DAI_FACE_CHANNEL_COUNT];     /* 0..1, on top of what its clip does */
    char     face_expression[16];   /* "happy", "afraid", ... empty = none       */
    float    face_amount;           /* 0..1 of it                                */
    float    face_life;             /* 0..1: blinks, breathes, the eyes wander   */
    int      face_seed;             /* another one blinks at other moments       */
    char     face_look[64];         /* the node it looks at, or "camera"         */
    float    face_attention;        /* 0..1: the eyes go first, then the head    */

    /* The kind of `camera` and `light` while they are switched off: turned on
     * again, a spot is a spot and not a bare bulb. 0 = never switched off.      */
    int      camera_off, light_off;
} dai_node_desc;

/* It is ground, water, a forest, the sky, the air or the weather: nothing at the node itself. */
static inline int dai_node_is_land(const dai_node_desc *r) {
    return r->terrain || r->water || r->scatter || r->sky || r->air || r->storm;
}

/* What its instances carry. */
static inline uint32_t dai_node_render_flags(const dai_node_desc *r) {
    return r->render_flags | (r->unseen_by_player ? (uint32_t)DAI_RI_UNSEEN : 0u);
}

/* What `blockout` holds. The numbers are the file format, so they never move -
 * a scene written today opens in a build that has learned a sixth shape. */
typedef enum dai_blockout_kind {
    DAI_BLOCKOUT_NONE = 0,
    DAI_BLOCKOUT_BOX,
    DAI_BLOCKOUT_CYLINDER,
    DAI_BLOCKOUT_STAIRS,
    DAI_BLOCKOUT_ARCH,
    DAI_BLOCKOUT_WEDGE,
    DAI_BLOCKOUT_KIND_COUNT
} dai_blockout_kind;

/* What `csg` holds. */
typedef enum dai_csg_op {
    DAI_CSG_NONE = 0,
    DAI_CSG_UNION,
    DAI_CSG_SUBTRACT,
    DAI_CSG_INTERSECT,
    DAI_CSG_OP_COUNT
} dai_csg_op;

DAI_API dai_node_desc dai_node_desc_default(void);
/* Friction as the node's `surface` or its own numbers say it. */
DAI_API dai_surface   dai_node_surface(const dai_node_desc *r);

DAI_API dai_doc *dai_doc_create(void);
DAI_API void     dai_doc_destroy(dai_doc *d);
DAI_API void     dai_doc_clear(dai_doc *d);   /* also drops undo history */

/* ---- nodes ------------------------------------------------------------- */

DAI_API dai_node   dai_doc_add(dai_doc *d, const dai_node_desc *desc);
/* Removes the node and every descendant. Undoable, ids come back unchanged. */
DAI_API dai_result dai_doc_remove(dai_doc *d, dai_node n);
/* For a running game, not for editing: adds under an id the caller chose (free,
 * and outside what dai_doc_add hands out), keeps the name as given and records
 * no undo step. DAI_INVALID_NODE when the id is taken or the parent is missing. */
DAI_API dai_node   dai_doc_add_at(dai_doc *d, dai_node id, const dai_node_desc *desc);
/* Forgets undo history and removed nodes, so loading and unloading for hours
 * does not grow the document. */
DAI_API void       dai_doc_purge(dai_doc *d);
DAI_API dai_result dai_doc_get(const dai_doc *d, dai_node n, dai_node_desc *out);
/* The record itself, for reading a field every tick without copying kilobytes.
 * NULL for an unknown node; valid until the document changes. */
DAI_API const dai_node_desc *dai_doc_peek(const dai_doc *d, dai_node n);
DAI_API dai_result dai_doc_set(dai_doc *d, dai_node n, const dai_node_desc *desc);
DAI_API int        dai_doc_valid(const dai_doc *d, dai_node n);
DAI_API uint32_t   dai_doc_count(const dai_doc *d);
/* Every live node, parents always before their children. */
DAI_API uint32_t   dai_doc_nodes(const dai_doc *d, dai_node *out, uint32_t max);
DAI_API uint32_t   dai_doc_children(const dai_doc *d, dai_node parent, dai_node *out, uint32_t max);
DAI_API dai_node   dai_doc_find(const dai_doc *d, const char *name);
/* Rejects cycles (a node cannot become its own descendant). */
DAI_API dai_result dai_doc_set_parent(dai_doc *d, dai_node n, dai_node parent);

/* Accumulated through the parent chain. Non uniform parent scale combined with
 * child rotation is applied component wise, without a shear correction - the
 * same approximation every engine of this shape makes. */
DAI_API dai_result dai_doc_world_transform(const dai_doc *d, dai_node n,
                                           dai_vec3 *pos, dai_quat *rot, dai_vec3 *scale);
/* Only the local place and turn (either may be NULL), and no step to undo: for what a running game moves
 * in every tick. An undo step keeps two whole records of the node, thousands of bytes each. */
DAI_API dai_result dai_doc_move(dai_doc *d, dai_node n, const dai_vec3 *position, const dai_quat *rotation);
/* Sets the local transform so the node ends up at this world transform. */
DAI_API dai_result dai_doc_set_world_position(dai_doc *d, dai_node n, dai_vec3 world_pos);
DAI_API dai_result dai_doc_set_world_rotation(dai_doc *d, dai_node n, dai_quat world_rot);

/* ---- undo -------------------------------------------------------------- */

/* Everything between begin and commit is one undo step, however many nodes it
 * touches. Nesting is counted, so helpers can bracket safely. A commit that
 * changed nothing does not push a step. */
DAI_API void dai_doc_begin(dai_doc *d, const char *name);
DAI_API void dai_doc_commit(dai_doc *d);
DAI_API void dai_doc_abort(dai_doc *d);       /* rolls back the open transaction */

DAI_API int         dai_doc_undo(dai_doc *d);
DAI_API int         dai_doc_redo(dai_doc *d);
DAI_API uint32_t    dai_doc_undo_depth(const dai_doc *d);
DAI_API uint32_t    dai_doc_redo_depth(const dai_doc *d);
DAI_API const char *dai_doc_undo_name(const dai_doc *d);
DAI_API const char *dai_doc_redo_name(const dai_doc *d);
/* Bumps on every committed change - cheap "is this unsaved" check. */
DAI_API uint64_t    dai_doc_revision(const dai_doc *d);
/* Moves when nodes come or go and when one is switched on or off as a lamp: whoever
 * keeps a list of the lamps reads it again then. */
DAI_API uint64_t    dai_doc_lamp_revision(const dai_doc *d);

/* ---- text format ------------------------------------------------------- */

/* Line based and diff friendly on purpose: a scene belongs in version control,
 * and a merge conflict in JSON braces helps nobody. Only fields that differ
 * from the default are written, so files stay readable and adding a field
 * later does not rewrite every scene. */
DAI_API dai_result dai_doc_save(const dai_doc *d, const char *path);
/* Replaces the contents and clears undo history. On a parse error nothing is
 * changed and `err` (if given) holds the line number and reason. */
DAI_API dai_result dai_doc_load(dai_doc *d, const char *path, char *err, size_t err_size);

/* ---- prefabs ----------------------------------------------------------- */

/* Writes the subtree rooted at `n` as a scene file of its own - the original
 * that instances point at. The root is written without a parent, so it can be
 * dropped anywhere. */
DAI_API dai_result dai_doc_prefab_save(const dai_doc *d, dai_node n, const char *path);

/* Loads that file in as a subtree under `parent` and marks the new root as an
 * instance of it. Everything it adds is one undo step. `path` is stored as
 * given, so pass it relative to the scene file if the scene is meant to be
 * portable. Returns the new root, or 0 with `err` filled. */
DAI_API dai_node dai_doc_prefab_instantiate(dai_doc *d, const char *path, dai_node parent,
                                            const char *base_dir, char *err, size_t err_size);

/* Throws away the children of every prefab instance and expands them again
 * from disk - what "I just edited the prefab" needs. Returns how many
 * instances were rebuilt. */
DAI_API uint32_t dai_doc_prefab_reload(dai_doc *d, const char *base_dir);
DAI_API dai_result dai_doc_from_text(dai_doc *d, const char *text, size_t len,
                                     char *err, size_t err_size);
/* Writes into `buf`; returns the number of bytes the text needs (excluding the
 * terminator), so a too small buffer is a size query, not a failure. */
DAI_API size_t     dai_doc_to_text(const dai_doc *d, char *buf, size_t buf_size);

/* ---- whole document snapshots ------------------------------------------
 *
 * A copy of every node, outside the undo stack. Play mode is what needs it:
 * pressing Play must be free, and pressing Stop must put the scene back the
 * way it was *including* everything the user dragged around while it ran -
 * Unity throws those away, and it is right to, because a change you made to
 * watch the physics is not a change to the scene.
 *
 * Restoring does NOT push an undo step: play mode is not an edit. */
typedef struct dai_doc_state dai_doc_state;
DAI_API dai_doc_state *dai_doc_state_capture(const dai_doc *d);
DAI_API void           dai_doc_state_free(dai_doc_state *s);
/* Returns the number of nodes that had to be changed back. */
DAI_API uint32_t       dai_doc_state_restore(dai_doc *d, const dai_doc_state *s);

/* ---- runtime sync ------------------------------------------------------ */

/* Reconciles a live scene against the document. Incremental: a node whose
 * revision has not moved is left alone, so physics keeps running underneath
 * instead of being reset to the document every frame. */
DAI_API dai_doc_sync *dai_doc_sync_create(dai_doc *d, dai_scene *scene);

/* Turns an asset path into render data. Fills up to `max` pieces and returns
 * how many the asset HAS - which may be more than max, so a caller that got a
 * full buffer can ask again with a bigger one. 0 means unresolved: missing
 * file, still loading, or a selector that names nothing. The node then falls
 * back to its shape mesh, visibly, instead of disappearing.
 *
 * More than one piece is the normal case, not an exception: a Blender file is
 * usually several objects, and forcing the user to make one scene node per
 * object would be an engine limitation leaking into their scene. Runs on the
 * sync thread. */
typedef uint32_t (*dai_asset_resolve_fn)(const char *path, dai_render_part *out,
                                         uint32_t max, void *user);
DAI_API void dai_doc_sync_resolver(dai_doc_sync *s, dai_asset_resolve_fn fn, void *user);

/* The shapes that make up the body of an asset, in the model's own space. Fills
 * up to `max` and returns how many there are; 0 keeps the node's own shape.
 * Only a node with a body and a box shape takes them (docs/SCENE_CHECK.md). */
typedef uint32_t (*dai_asset_hitbox_fn)(const char *path, dai_compound_part *out,
                                        uint32_t max, void *user);
DAI_API void dai_doc_sync_hitboxes(dai_doc_sync *s, dai_asset_hitbox_fn fn, void *user);
DAI_API void          dai_doc_sync_destroy(dai_doc_sync *s);
/* Returns how many nodes were created, updated or destroyed. 0 = nothing to do. */
DAI_API uint32_t      dai_doc_sync_apply(dai_doc_sync *s);
/* Puts solid parts of moving bodies where their carriers are; once per tick. */
DAI_API void          dai_doc_sync_move_parts(dai_doc_sync *s);
/* Pushes live physics transforms back into the document - what "stop play mode
 * and keep the result" needs. Returns the number of nodes written. */
DAI_API uint32_t      dai_doc_sync_pull(dai_doc_sync *s, const char *undo_name);

/* Forget what the live world currently looks like and write the document over
 * all of it on the next apply, velocities zeroed. This is what "stop play mode"
 * needs: the simulation has moved everything, and no revision changed. */
DAI_API void dai_doc_sync_reset(dai_doc_sync *s);

DAI_API dai_entity dai_doc_sync_entity(const dai_doc_sync *s, dai_node n);
DAI_API dai_node   dai_doc_sync_node(const dai_doc_sync *s, dai_entity e);
DAI_API dai_node   dai_doc_sync_node_of_body(const dai_doc_sync *s, dai_body b);
/* The vehicle built for a node, DAI_INVALID_VEHICLE when there is none. */
DAI_API dai_vehicle dai_doc_sync_vehicle(const dai_doc_sync *s, dai_node n);
DAI_API dai_scene *dai_doc_sync_scene(const dai_doc_sync *s);
DAI_API dai_doc   *dai_doc_sync_doc(const dai_doc_sync *s);

#ifdef __cplusplus
}
#endif

#endif /* DAI_DOC_H */
