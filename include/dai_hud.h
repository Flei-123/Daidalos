// The in-game HUD: Text, Image and Button components drawn over the picture.
// Part of the engine core (src/hud/), shared by the shipped runtime, the agent
// tool and the editor's Game view - none of them needs the editor library.
#ifndef DAI_HUD_H
#define DAI_HUD_H

#include "dai_doc.h"
#include "dai_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Draws every Text component of `doc` into the rectangle given, through `ui`.
 *
 * It lives in the engine core rather than in a host because BOTH hosts need it and they
 * must agree: what the Game view shows and what the exported game shows have
 * to be the same picture, or the editor is a rehearsal for a different play.
 * The exported runtime calls exactly this function with its whole window.
 *
 * `resolve` turns what the component holds into what the player reads - see
 * dai_strings_resolve. Null means "the text is the text", which is right for
 * a project with no string tables.
 *
 * `scale` is the UI scale, so a HUD authored at 24 px is 24 px on a 4K
 * display too rather than a sixth of the size. */
typedef const char *(*dai_hud_resolve_fn)(const char *text, void *user);
/* Turns a project path into a texture the renderer already holds. Null means
 * "this host has no textures", and then Image components simply do not draw -
 * which is the right behaviour for a headless test, not an error. */
typedef uint32_t (*dai_hud_image_fn)(const char *path, float *out_w, float *out_h, void *user);
DAI_API void dai_hud_images(dai_hud_image_fn fn, void *user);

/* Where the last dai_hud_draw put a node's UI, in screen pixels. The editor
 * uses it to draw a frame around the selected element and to drag it; nothing
 * else can know, because the anchor maths lives inside the draw. Returns 0
 * when that node drew nothing this frame. */
DAI_API int dai_hud_rect_of(dai_node n, float *x, float *y, float *w, float *h);

/* Every rectangle a node draws, oldest first: `kind` 0 is its Image, 1 its
 * Text. Returns 0 past the end. A node with both has two, in two places, and
 * both have to be selectable - which is why dai_hud_rect_of is not enough. */
DAI_API int dai_hud_rect_nth(dai_node n, int index, int *kind,
                             float *x, float *y, float *w, float *h);

/* Once per frame, BEFORE the first dai_hud_draw of that frame. Tells the HUD
 * that a new frame started, so several draws (Scene view and Game view) add to
 * one list of rectangles instead of each throwing away the last one's. */
DAI_API void dai_hud_frame(void);

/* The UI node under the pointer, topmost first. 1 when there is one. */
DAI_API int dai_hud_pick(float mx, float my, dai_node *out);

/* Buttons answer the pointer only while this is on. The host turns it on for
 * the Game view during Play and off again straight after - the same HUD is
 * drawn a second time over the Scene view, and a button that fired there
 * would go off every time you tried to move it. */
DAI_API void dai_hud_interactive(int on);

/* Marks the draw whose rectangles may be EDITED - the Scene view's copy. The
 * Game view is what the player sees; grips there would let you resize the
 * picture the game is showing. */
DAI_API void dai_hud_editable(int on);

/* Resolves {name} inside a HUD label against the script on node `n`. Write
 * the value into `out` and return 1; return 0 for a name you do not know and
 * the placeholder is left on screen, which is what the editor wants. */
typedef int (*dai_hud_var_fn)(dai_node n, const char *name, char *out,
                              size_t out_size, void *user);
DAI_API void dai_hud_vars(dai_hud_var_fn fn, void *user);

/* The buttons clicked since the last call, and forgets them. */
DAI_API uint32_t dai_hud_take_clicks(dai_node *out, uint32_t max);
/* Everything but what is on a screen in the scene (docs/SCREENS.md)... */
DAI_API void dai_hud_draw(struct dai_ui *ui, struct dai_doc *doc,
                          float x, float y, float w, float h, float scale,
                          dai_hud_resolve_fn resolve, void *user);
/* ...and what is on one: the components of the nodes below `screen`. */
DAI_API void dai_hud_draw_screen(struct dai_ui *ui, struct dai_doc *doc, dai_node screen,
                                 float w, float h, dai_hud_resolve_fn resolve, void *user);

#ifdef __cplusplus
}
#endif

#endif
