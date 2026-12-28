// The HUD a scene describes: Text, Image and Button components. They are elements of the one UI
// (dai_uikit.h), only written in the scene instead of in a script.
#ifndef DAI_HUD_H
#define DAI_HUD_H

#include "dai_doc.h"
#include "dai_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What a component holds to what the player reads (dai_strings_resolve). Null: the text is the text. */
typedef const char *(*dai_hud_resolve_fn)(const char *text, void *user);
/* Resolves {name} inside a label against the script on node `n`. Write the value into `out` and
 * return 1; 0 for a name you do not know, which leaves the placeholder visible. */
typedef int (*dai_hud_var_fn)(dai_node n, const char *name, char *out, size_t out_size, void *user);
DAI_API void dai_hud_vars(dai_hud_var_fn fn, void *user);

/* ---- for an editor that shows the HUD inside its own dai_ui ------------------------------------- */

/* A project path to a texture, 0 when it does not load. */
typedef uint32_t (*dai_hud_image_fn)(const char *path, float *out_w, float *out_h, void *user);
DAI_API void dai_hud_images(dai_hud_image_fn fn, void *user);
/* A font atlas to a texture. Without it the HUD is laid out but its words do not show. */
typedef uint32_t (*dai_hud_texture_fn)(const uint8_t *rgba, uint32_t width, uint32_t height, void *user);
DAI_API void dai_hud_textures(dai_hud_texture_fn fn, void *user);

/* Draws everything but what is on a screen in the scene into the rectangle given. */
DAI_API void dai_hud_draw(struct dai_ui *ui, struct dai_doc *doc, float x, float y, float w, float h,
                          dai_hud_resolve_fn resolve, void *user);

/* Every rectangle a node draws, oldest first: `kind` 0 is its Image, 1 its Text. 0 past the end. */
DAI_API int dai_hud_rect_of(dai_node n, float *x, float *y, float *w, float *h);
DAI_API int dai_hud_rect_nth(dai_node n, int index, int *kind, float *x, float *y, float *w, float *h);
/* Once per frame, BEFORE the first dai_hud_draw of that frame, so that several draws (Scene view
 * and Game view) add to one list of rectangles. */
DAI_API void dai_hud_frame(void);
/* The UI node under the pointer, topmost first, among the draws marked editable. 1 when there is one. */
DAI_API int dai_hud_pick(float mx, float my, dai_node *out);
/* Buttons answer the pointer only while this is on (the Game view during Play). */
DAI_API void dai_hud_interactive(int on);
/* Marks the draw whose rectangles may be selected and dragged: the Scene view's copy. */
DAI_API void dai_hud_editable(int on);
/* The buttons clicked since the last call, and forgets them. */
DAI_API uint32_t dai_hud_take_clicks(dai_node *out, uint32_t max);

#ifdef __cplusplus
}

#include "dai_script_ui.h"
#include "dai_uikit.h"

/* The `ui` of behaviours that run inside the editor: what they declare is drawn with the HUD. */
dai_script_ui_host dai_hud_script_host();
/* Forgets their trees, when Play stops. */
void dai_hud_script_reset();

/* Declares the components below `screen` (DAI_INVALID_NODE: the player's) as roots of the UI, on
 * the UI screen `name`. Their ids are "hud:<node>:text" and "hud:<node>:image". */
void dai_hud_declare(daiui::Context &context, const dai_doc *doc, dai_node screen, const std::string &name,
                     dai_hud_resolve_fn resolve, void *user);
#endif

#endif
