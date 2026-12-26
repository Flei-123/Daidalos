// dai_hud_draw: lays out and draws every HUD component of a document.
#include "hud_internal.hpp"

#include <cstdio>
#include <cstring>

namespace daihud {
namespace {

// Returns the button state so that a button with a background AND a label
// reacts as one thing: both tint together, and the background is the hit box.
int draw_image(dai_ui *ui, dai_node id, const dai_node_desc &r,
               float x, float y, float w, float h, float scale) {
    // ---- Image ---------------------------------------------------------
    // Drawn before the text of the same frame, so a label on a panel is a
    // label on a panel and not behind it. Both live on their own node in
    // practice; when they share one, the picture is the background.
    if (!r.image_on || r.disabled || !r.image[0]) return 0;
    float iw = 0.0f, ih = 0.0f;
    uint32_t tex = 0;
    if (!image_texture(r.image, &tex, &iw, &ih)) return 0;
    int btn = 0;
    float dw = r.image_w > 0.0f ? r.image_w : (iw > 0.0f ? iw : 64.0f);
    float dh = r.image_h > 0.0f ? r.image_h : (ih > 0.0f ? ih : 64.0f);
    dw *= scale; dh *= scale;
    int ia = r.image_anchor < 0 ? 0 : (r.image_anchor > 8 ? 8 : r.image_anchor);
    const float IPAD = 8.0f * scale;
    float icol = (float)(ia % 3), irow = (float)(ia / 3);
    float ix = x + IPAD + (w - 2.0f * IPAD - dw) * (icol * 0.5f) + r.image_x * scale;
    float iy = y + IPAD + (h - 2.0f * IPAD - dh) * (irow * 0.5f) + r.image_y * scale;
    uint32_t tint = 0xFFFFFFFFu;
    if (r.image_color.x != 0.0f || r.image_color.y != 0.0f || r.image_color.z != 0.0f) {
        auto ch = [](float v) -> uint32_t {
            float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            return (uint32_t)(c * 255.0f + 0.5f);
        };
        tint = 0xFF000000u | (ch(r.image_color.z) << 16) |
               (ch(r.image_color.y) << 8) | ch(r.image_color.x);
    }
    if (r.button_on && !r.disabled) {
        btn = button_state(ui, id, ix, iy, dw, dh);
        tint = button_tint(r, btn, tint);
    }
    if (tex) {
        dai_ui_image_at(ui, tex, ix, iy, dw, dh, 0, 0, 1, 1, tint);
    } else {
        // The file is named and it did not load. Before this the
        // component drew NOTHING - no picture, no rectangle, no
        // message - so "I see no image in the UI" was the only
        // symptom there was, and it could not even be selected to
        // ask what was wrong. Now it shows where it would be and
        // says what it wanted.
        dai_ui_rect(ui, ix, iy, dw, dh, 0x30FFFFFFu);
        dai_ui_rect_outline(ui, ix, iy, dw, dh, 1.0f, 0xFF3D84D8u);
        dai_ui_line(ui, ix, iy, ix + dw, iy + dh, 1.0f, 0x803D84D8u);
        dai_ui_line(ui, ix + dw, iy, ix, iy + dh, 1.0f, 0x803D84D8u);
        const char *bn = r.image;
        for (const char *q = r.image; *q; ++q)
            if (*q == '/' || *q == '\\') bn = q + 1;
        dai_ui_text(ui, ix + 4.0f, iy + 3.0f, "image not loaded", 0xFFFFFFFFu);
        dai_ui_text(ui, ix + 4.0f, iy + 3.0f + dai_ui_text_height(ui) + 2.0f,
                    bn, 0xFFC8C8C8u);
    }
    // Registered either way: an element you cannot select is an
    // element you cannot fix.
    add_rect(id, KIND_IMAGE, ix, iy, dw, dh);
    return btn;
}

void draw_label(dai_ui *ui, dai_node id, const dai_node_desc &r, int btn,
                float x, float y, float w, float h, float scale,
                dai_hud_resolve_fn resolve, void *user) {
    if (!r.text_on || r.disabled) return;
    // `hidden` deliberately does NOT hide the label. It is the MESH
    // renderer's checkbox, and every node here draws a box unless it is
    // ticked - so a label-only object is a hidden one BY CONSTRUCTION.
    // Honouring `hidden` here made a HUD node a choice between "shows a
    // grey box in the middle of the game" and "shows nothing", which is
    // no choice at all. The Text component is its own renderer; the two
    // switches are about two different things.

    char shown[256];
    const char *txt = r.text;
    if (resolve) {
        const char *out = resolve(r.text, user);
        if (out) { std::snprintf(shown, sizeof(shown), "%s", out); txt = shown; }
    }
    if (!txt || !txt[0]) return;

    // {score} -> what the script says. Before the markup, so a value can
    // carry its own colour tag, and before the wrap, because a number is
    // not the same width as its name.
    std::string expanded;
    if (std::strchr(txt, '{')) {
        expand_vars(id, txt, expanded);
        txt = expanded.c_str();
    }

    // Tags out, styles kept. Everything below works on the WORDS - the
    // wrap, the widths, the autosize - because "<b>" is not two
    // characters wide on screen and a layout that measures it is wrong by
    // exactly the length of the markup.
    std::string plain;
    std::vector<Style> rich;
    parse_rich(txt, plain, rich);
    if (plain.empty()) return;

    float px = r.text_size > 0.0f ? r.text_size : 24.0f;
    // The atlas is one size; a label asks for another. dai_ui_text_scaled
    // draws at the ratio, which is what makes a 48 px title possible
    // without a second font.
    float k = px / (dai_ui_text_height(ui) > 0.0f ? dai_ui_text_height(ui) : 13.0f);

    // The box, if there is one. Without it the label is as wide as its
    // words; with it the text wraps, and with autosize it also shrinks
    // until it fits - which is the only honest answer to "the German
    // translation is a third longer and the box did not grow".
    float boxw = r.text_w * scale, boxh = r.text_h * scale;
    std::vector<std::string> lines;
    float lh = 0.0f, block_h = 0.0f, widest = 0.0f;
    for (int attempt = 0; attempt < 40; ++attempt) {
        wrap_text(ui, plain, boxw > 0.0f ? boxw : 0.0f, k, lines);
        lh = dai_ui_text_height(ui) * k * 1.25f;
        block_h = lh * (float)lines.size();
        widest = 0.0f;
        for (const std::string &l : lines) {
            float lw = dai_ui_text_width(ui, l.c_str()) * k;
            if (lw > widest) widest = lw;
        }
        if (!r.text_autosize || boxh <= 0.0f) break;
        if (block_h <= boxh && (boxw <= 0.0f || widest <= boxw)) break;
        // 4% a step: enough to converge in a few dozen tries, small enough
        // that the result is not visibly quantised.
        k *= 0.96f;
        if (k * dai_ui_text_height(ui) < 6.0f) break;   // a floor: unreadable is not a fit
    }
    // Inside a box the block is laid out against the BOX, not the words -
    // otherwise a centred paragraph re-centres itself every time a word
    // changes length.
    if (boxw > 0.0f) widest = boxw;
    if (boxh > 0.0f && block_h < boxh) block_h = boxh;

    // 0..8 in reading order: column is anchor%3, row is anchor/3.
    int a = r.text_anchor < 0 ? 0 : (r.text_anchor > 8 ? 8 : r.text_anchor);
    const float PAD = 8.0f * scale;
    float col = (float)(a % 3), row = (float)(a / 3);
    float bx = x + PAD + (w - 2.0f * PAD - widest) * (col * 0.5f);
    float by = y + PAD + (h - 2.0f * PAD - block_h) * (row * 0.5f);
    bx += r.text_x * scale;
    by += r.text_y * scale;

    // 0,0,0 means "no colour chosen" here as everywhere else in the
    // document, and for text the useful default is white.
    uint32_t col32;
    if (r.text_color.x == 0.0f && r.text_color.y == 0.0f && r.text_color.z == 0.0f)
        col32 = 0xFFFFFFFFu;
    else {
        auto ch = [](float v) -> uint32_t {
            float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            return (uint32_t)(c * 255.0f + 0.5f);
        };
        col32 = 0xFF000000u | (ch(r.text_color.z) << 16) | (ch(r.text_color.y) << 8) | ch(r.text_color.x);
    }

    add_rect(id, KIND_TEXT, bx, by, widest, block_h);
    // A label with no background is still a button; the words ARE the
    // rectangle. Only worked out here when the Image did not already do it.
    if (r.button_on && !r.disabled) {
        if (!r.image_on || !r.image[0])
            btn = button_state(ui, id, bx, by, widest, block_h);
        col32 = button_tint(r, btn, col32);
    }
    // Where each wrapped line sits in the unwrapped words, so a line
    // knows which styles are its own. Searched forward rather than
    // counted: the wrap drops the space it broke at, and counting would
    // drift by one character per line for the rest of the paragraph.
    size_t cur = 0;
    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string &ln = lines[li];
        size_t at = plain.find(ln, cur);
        if (at == std::string::npos) at = cur;
        cur = at + ln.size();

        // Centre and right anchors centre EACH line inside the block, so
        // a two line centred title looks centred rather than ragged.
        float lw = dai_ui_text_width(ui, ln.c_str()) * k;
        // The block's own alignment wins over the anchor's. 0 keeps the
        // old behaviour: lines follow whichever corner the block is
        // pinned to, which is right until it is not.
        float af = (r.text_align == 1) ? 0.0f
                 : (r.text_align == 2) ? 0.5f
                 : (r.text_align == 3) ? 1.0f : (col * 0.5f);
        float lx = bx + (widest - lw) * af;
        float ly = by + lh * (float)li;
        float th = dai_ui_text_height(ui) * k;
        float rule = th * 0.075f < 1.0f ? 1.0f : th * 0.075f;

        // Runs of one style. Plain text is ONE run, so the common case is
        // the same two draws it always was.
        size_t s0 = 0;
        float rx = lx;
        while (s0 < ln.size()) {
            Style sy = at + s0 < rich.size() ? rich[at + s0] : Style{ 0, 0 };
            size_t s1 = s0 + 1;
            while (s1 < ln.size()) {
                Style s2 = at + s1 < rich.size() ? rich[at + s1] : Style{ 0, 0 };
                if (s2.f != sy.f || s2.col != sy.col) break;
                ++s1;
            }
            std::string run = ln.substr(s0, s1 - s0);
            float rw = dai_ui_text_width(ui, run.c_str()) * k;
            uint32_t rc = sy.col ? sy.col : col32;
            // A one pixel shadow. Not decoration: white text on a bright
            // sky is unreadable, and every game HUD in existence does this.
            dai_ui_text_scaled(ui, rx + 1.0f * scale, ly + 1.0f * scale, run.c_str(),
                               0xB0000000u, k);
            dai_ui_text_scaled(ui, rx, ly, run.c_str(), rc, k);
            // Bold out of one face: the same run again, a hair to the
            // right. Not a real bold cut and it does not pretend to be
            // one - it is what a single atlas can honestly do.
            if (sy.f & STYLE_BOLD) dai_ui_text_scaled(ui, rx + 0.9f, ly, run.c_str(), rc, k);
            if (sy.f & STYLE_UNDERLINE) dai_ui_rect(ui, rx, ly + th * 0.98f, rw, rule, rc);
            if (sy.f & STYLE_STRIKE) dai_ui_rect(ui, rx, ly + th * 0.55f, rw, rule, rc);
            rx += rw;
            s0 = s1;
        }
    }
}

// The screen a node lies on, itself or the nearest above it; DAI_INVALID_NODE: the player's.
dai_node screen_of(const dai_doc *doc, dai_node id, const dai_node_desc &record) {
    dai_node_desc r = record;
    while (!r.screen) {
        id = r.parent;
        if (id == DAI_INVALID_NODE || dai_doc_get(doc, id, &r) != DAI_OK) return DAI_INVALID_NODE;
    }
    return id;
}

struct Area { float x, y, w, h, scale; };

void draw_on(dai_ui *ui, dai_doc *doc, dai_node screen, const Area &a, dai_hud_resolve_fn resolve, void *user) {
    std::vector<dai_node> ids(dai_doc_count(doc));
    const uint32_t n = ids.empty() ? 0 : dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    if (!n) return;
    begin_draw();
    dai_ui_clip_begin(ui, a.x, a.y, a.w, a.h);
    for (uint32_t i = 0; i < n; ++i) {
        dai_node_desc r{};
        if (dai_doc_get(doc, ids[i], &r) != DAI_OK || !(r.image_on || r.text_on)) continue;
        if (screen_of(doc, ids[i], r) != screen) continue;
        // Image first, so a label on a panel is on the panel and not behind it.
        const int btn = draw_image(ui, ids[i], r, a.x, a.y, a.w, a.h, a.scale);
        draw_label(ui, ids[i], r, btn, a.x, a.y, a.w, a.h, a.scale, resolve, user);
    }
    dai_ui_clip_end(ui);
}

}  // namespace
}  // namespace daihud

void dai_hud_draw(dai_ui *ui, dai_doc *doc, float x, float y, float w, float h,
                  float scale, dai_hud_resolve_fn resolve, void *user) {
    if (!ui || !doc || w <= 0.0f || h <= 0.0f) return;
    daihud::draw_on(ui, doc, DAI_INVALID_NODE, { x, y, w, h, scale > 0.0f ? scale : 1.0f }, resolve, user);
}

void dai_hud_draw_screen(dai_ui *ui, dai_doc *doc, dai_node screen, float w, float h, dai_hud_resolve_fn resolve,
                         void *user) {
    if (!ui || !doc || screen == DAI_INVALID_NODE || w <= 0.0f || h <= 0.0f) return;
    daihud::draw_on(ui, doc, screen, { 0, 0, w, h, 1.0f }, resolve, user);
}
