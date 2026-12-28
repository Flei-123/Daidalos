// Layout through Clay (thirdparty/clay, zlib). Needs C++20 for Clay's header (tools/sources.sh).
#define CLAY_IMPLEMENTATION
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "../../thirdparty/clay/clay.h"

#include "layout.hpp"

#include <algorithm>

namespace daiui {
namespace {

struct Pass {
    Tree *tree;
    FontBook *fonts;
    std::string failure;
};

Clay_Dimensions measure(Clay_StringSlice text, Clay_TextElementConfig *config, void *user) {
    const Pass &pass = **(Pass **)user;
    const Face &face = pass.fonts->at(config->fontId);
    return { FontBook::width(face, text.chars, (size_t)text.length), (float)config->lineHeight };
}

void on_error(Clay_ErrorData error) {
    Pass *pass = *(Pass **)error.userData;
    if (pass) pass->failure.assign(error.errorText.chars, (size_t)error.errorText.length);
}

Clay_String clay_string(const std::string &s) { return { false, (int32_t)s.size(), s.data() }; }
Clay_ElementId id_of(int index) { return Clay_GetElementIdWithIndex(CLAY_STRING("box"), (uint32_t)index); }
uint16_t units(float v) { return (uint16_t)std::max(0.0f, v + 0.5f); }

Clay_SizingAxis axis(const Length &length, float min, float max, bool stretch) {
    Clay_SizingAxis out{};
    if (length.mode == Length::PERCENT) {
        out.type = CLAY__SIZING_TYPE_PERCENT;
        out.size.percent = length.value;
        return out;
    }
    if (length.mode == Length::UNITS) {
        out.type = CLAY__SIZING_TYPE_FIXED;
        out.size.minMax = { length.value, length.value };
        return out;
    }
    out.type = length.mode == Length::GROW || stretch ? CLAY__SIZING_TYPE_GROW : CLAY__SIZING_TYPE_FIT;
    out.size.minMax = { min, max };
    return out;
}

bool row_like(const Box &box) {
    return box.kind == Kind::ROW || box.style.horizontal || box.kind == Kind::SLIDER ||
           box.kind == Kind::TOGGLE || box.kind == Kind::CHOICE;
}

Clay_LayoutConfig layout_of(const Tree &tree, const Box &box) {
    const Style &s = box.style;
    const Box *parent = box.parent < 0 ? nullptr : &tree.boxes[(size_t)box.parent];
    const bool stretched = parent && parent->style.align == Align::STRETCH;
    Clay_LayoutConfig c{};
    c.sizing.width = axis(s.width, s.min_width, s.max_width, stretched && !row_like(*parent));
    c.sizing.height = axis(s.height, s.min_height, s.max_height, stretched && row_like(*parent));
    const float edge = s.border;
    c.padding = { units(s.padding[3] + edge), units(s.padding[1] + edge), units(s.padding[0] + edge),
                  units(s.padding[2] + edge) };
    c.childGap = units(s.gap);
    const bool row = row_like(box);
    c.layoutDirection = row ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM;
    // justify runs along the direction, align across it
    const Align x = row ? s.justify : s.align, y = row ? s.align : s.justify;
    c.childAlignment.x = x == Align::CENTER ? CLAY_ALIGN_X_CENTER : x == Align::END ? CLAY_ALIGN_X_RIGHT
                                                                                    : CLAY_ALIGN_X_LEFT;
    c.childAlignment.y = y == Align::CENTER ? CLAY_ALIGN_Y_CENTER : y == Align::END ? CLAY_ALIGN_Y_BOTTOM
                                                                                    : CLAY_ALIGN_Y_TOP;
    return c;
}

void declare_spring() {
    Clay__OpenElement();
    Clay_ElementDeclaration spring{};
    spring.layout.sizing = { axis(Length{ Length::GROW, 0 }, 0, 0, false), axis(Length{ Length::GROW, 0 }, 0, 0, false) };
    Clay__ConfigureOpenElement(spring);
    Clay__CloseElement();
}

// Greedy word wrap, only to decide whether a size fits its box.
bool fits(const Face &face, const std::string &words, float width, float height, float line_height) {
    float lines = 1, used = 0;
    const float space = FontBook::width(face, " ", 1);
    for (size_t from = 0; from <= words.size();) {
        const size_t to = std::min(words.find_first_of(" \n", from), words.size());
        const float w = FontBook::width(face, words.data() + from, to - from);
        if (width > 0 && w > width) return false;
        if (used > 0 && width > 0 && used + space + w > width) { ++lines; used = w; }
        else used += (used > 0 ? space : 0) + w;
        if (to < words.size() && words[to] == '\n') { ++lines; used = 0; }
        from = to + 1;
    }
    return height <= 0 || lines * face.size * line_height <= height;
}

const Face &face_for(Pass &pass, Box &box, const View &view) {
    Style &s = box.style;
    const Face *face = &pass.fonts->face(s.font, s.font_size, view.scale);
    if (!s.fit || s.height.mode != Length::UNITS) return *face;
    const float width = s.width.mode == Length::UNITS ? s.width.value - s.padding[1] - s.padding[3] : 0;
    // 8% a step converges fast and is not visibly quantised
    while (s.font_size > 8 && !fits(*face, box.text.words, width, s.height.value, s.line_height)) {
        s.font_size *= 0.92f;
        face = &pass.fonts->face(s.font, s.font_size, view.scale);
    }
    return *face;
}

void declare_text(Pass &pass, Box &box, int index, const View &view) {
    const Style &s = box.style;
    const Face &face = face_for(pass, box, view);
    Clay_TextElementConfig config{};
    config.userData = (void *)(intptr_t)(index + 1);
    config.fontId = (uint16_t)face.index;
    config.fontSize = units(face.size);
    config.lineHeight = units(face.size * s.line_height);
    config.wrapMode = s.wrap ? CLAY_TEXT_WRAP_WORDS : CLAY_TEXT_WRAP_NEWLINES;
    config.textAlignment = s.text_align == Align::CENTER ? CLAY_TEXT_ALIGN_CENTER
                         : s.text_align == Align::END ? CLAY_TEXT_ALIGN_RIGHT : CLAY_TEXT_ALIGN_LEFT;
    Clay__OpenTextElement(clay_string(box.text.words), Clay__StoreTextElementConfig(config));
}

void declare(Pass &pass, int index, const View &view) {
    Box &box = pass.tree->boxes[(size_t)index];
    Clay__OpenElement();
    Clay_ElementDeclaration element{};
    element.id = id_of(index);
    element.layout = layout_of(*pass.tree, box);
    if (box.kind == Kind::SCROLL) {
        element.clip.vertical = true;
        element.clip.childOffset = { 0, -box.scroll };
    }
    Clay__ConfigureOpenElement(element);
    if (!box.text.words.empty()) declare_text(pass, box, index, view);
    if (box.kind == Kind::SLIDER || box.kind == Kind::TOGGLE || box.kind == Kind::CHOICE) {
        // label left, the control's own room right; paint.cpp draws into it
        if (!box.text.words.empty()) declare_spring();
        Clay__OpenElement();
        Clay_ElementDeclaration room{};
        room.layout.sizing = { axis(Length{ Length::UNITS, box.style.control_width }, 0, 0, false),
                               axis(Length{ Length::UNITS, box.style.font_size }, 0, 0, false) };
        Clay__ConfigureOpenElement(room);
        Clay__CloseElement();
    }
    for (size_t i = 0; i < box.children.size(); ++i) {
        if (i && box.style.justify == Align::BETWEEN) declare_spring();
        declare(pass, box.children[i], view);
    }
    Clay__CloseElement();
}

// The root's place on the screen: an outer box as large as the screen aligns it.
void declare_screen(Pass &pass, const View &view) {
    const Box &root = pass.tree->boxes[0];
    const std::string anchor = root.node.string("anchor", "top-left");
    Clay__OpenElement();
    Clay_ElementDeclaration screen{};
    screen.layout.sizing = { axis(Length{ Length::UNITS, view.width }, 0, 0, false),
                             axis(Length{ Length::UNITS, view.height }, 0, 0, false) };
    const float *m = root.style.margin;
    screen.layout.padding = { units(m[3]), units(m[1]), units(m[0]), units(m[2]) };
    const bool left = anchor.find("left") != std::string::npos, right = anchor.find("right") != std::string::npos;
    const bool top = anchor.find("top") != std::string::npos, bottom = anchor.find("bottom") != std::string::npos;
    screen.layout.childAlignment.x = left ? CLAY_ALIGN_X_LEFT : right ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_CENTER;
    screen.layout.childAlignment.y = top ? CLAY_ALIGN_Y_TOP : bottom ? CLAY_ALIGN_Y_BOTTOM : CLAY_ALIGN_Y_CENTER;
    Clay__ConfigureOpenElement(screen);
    declare(pass, 0, view);
    Clay__CloseElement();
}

void collect_lines(Tree &tree, Clay_RenderCommandArray commands, float dx, float dy) {
    for (int32_t i = 0; i < commands.length; ++i) {
        const Clay_RenderCommand &c = *Clay_RenderCommandArray_Get(&commands, i);
        if (c.commandType != CLAY_RENDER_COMMAND_TYPE_TEXT) continue;
        Box &box = tree.boxes[(size_t)((intptr_t)c.userData - 1)];
        const Clay_StringSlice slice = c.renderData.text.stringContents;
        const size_t at = (size_t)(slice.chars - slice.baseChars);
        TextLine line;
        line.words.assign(slice.chars, (size_t)slice.length);
        line.styles.assign(box.text.styles.begin() + (long)std::min(at, box.text.styles.size()),
                           box.text.styles.begin() + (long)std::min(at + (size_t)slice.length, box.text.styles.size()));
        line.styles.resize(line.words.size());
        line.rect = { c.boundingBox.x + dx, c.boundingBox.y + dy, c.boundingBox.width, c.boundingBox.height };
        box.lines.push_back(std::move(line));
    }
}

}  // namespace

struct Layout::Data {
    std::vector<uint8_t> memory;
    Clay_Context *context = nullptr;
    Pass *current = nullptr;
};

Layout::Layout() : d(new Data) {
    Clay_SetCurrentContext(nullptr);
    d->memory.resize(Clay_MinMemorySize());
    const Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(d->memory.size(), d->memory.data());
    d->context = Clay_Initialize(arena, { 1, 1 }, { on_error, &d->current });
    Clay_SetMeasureTextFunction(measure, &d->current);
    Clay_SetCullingEnabled(false);      // what is off the screen is reported as clipped, not dropped
}

Layout::~Layout() {
    if (Clay_GetCurrentContext() == d->context) Clay_SetCurrentContext(nullptr);
}

bool Layout::run(Tree &tree, const View &view, FontBook &fonts, std::string *error) {
    if (tree.boxes.empty()) return true;
    Pass pass{ &tree, &fonts, {} };
    d->current = &pass;
    Clay_SetCurrentContext(d->context);
    Clay_SetLayoutDimensions({ view.width, view.height });
    Clay_BeginLayout();
    declare_screen(pass, view);
    const Clay_RenderCommandArray commands = Clay_EndLayout();
    const float dx = (float)tree.boxes[0].node.number("x", 0), dy = (float)tree.boxes[0].node.number("y", 0);
    for (size_t i = 0; i < tree.boxes.size(); ++i) {
        Box &box = tree.boxes[i];
        const Clay_ElementData data = Clay_GetElementData(id_of((int)i));
        const Clay_BoundingBox &b = data.boundingBox;
        box.rect = data.found ? Rect{ b.x + dx, b.y + dy, b.width, b.height } : Rect{};
        box.lines.clear();
    }
    collect_lines(tree, commands, dx, dy);
    for (Box &box : tree.boxes) {
        if (box.kind != Kind::SCROLL) continue;
        float bottom = box.rect.y;
        for (int child : box.children) {
            const Rect &r = tree.boxes[(size_t)child].rect;
            bottom = std::max(bottom, r.y + r.h + box.scroll);
        }
        box.content_height = bottom - box.rect.y + box.style.padding[2];
    }
    d->current = nullptr;
    if (!pass.failure.empty() && error) *error = "ui layout: " + pass.failure;
    return pass.failure.empty();
}

}  // namespace daiui
