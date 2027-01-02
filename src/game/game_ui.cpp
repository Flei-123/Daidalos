// The UI context of a running game: its host (words, pictures, fonts) and its pictures.
#include "game_ui.hpp"
#include "screen_views.hpp"
#include "dai_hud.h"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

std::string asset_bytes(const std::string &path) {
    size_t n = 0;
    void *bytes = dai_vfs_read(path.c_str(), &n);
    std::string out = bytes ? std::string((const char *)bytes, n) : std::string();
    if (bytes) dai_vfs_free(bytes);
    return out;
}

// Width and height stand at a fixed place in a PNG's first chunk.
void png_size(const std::string &bytes, float *width, float *height) {
    if (bytes.size() < 24 || bytes.compare(1, 3, "PNG") != 0) return;
    auto be32 = [&](size_t at) {
        uint32_t v = 0;
        for (size_t i = at; i < at + 4; ++i) v = v << 8 | (uint8_t)bytes[i];
        return (float)v;
    };
    *width = be32(16);
    *height = be32(20);
}

daiui::Image picture(GameUi &ui, const std::string &path) {
    const auto known = ui.pictures.find(path);
    if (known != ui.pictures.end()) return known->second;
    daiui::Image out;
    const std::string bytes = asset_bytes("assets/" + path);
    // the size is needed for the layout even when nothing can show the picture
    png_size(bytes, &out.width, &out.height);
    if (!state().renderer) return out;
    if (!bytes.empty()) {
        out.texture = dai_render_texture_load_memory(state().renderer, bytes.data(), bytes.size(), DAI_TEXTURE_PICTURE);
        ui.textures.push_back(out.texture);
    }
    ui.pictures.emplace(path, out);
    return out;
}

const char *resolve_words(const char *text, void *) {
    static std::string words;
    words = translate(text, nullptr);
    return words.c_str();
}

bool screen_exists(const std::string &name) {
    dai_node_desc r{};
    const dai_node node = dai_doc_find(state().doc, name.c_str());
    return node != DAI_INVALID_NODE && dai_doc_get(state().doc, node, &r) == DAI_OK && r.screen;
}

// The HUD of the scene, on the player's picture and on every screen in the scene.
void declare_scene_hud(GameUi &ui) {
    daiui::Context &context = *ui.context;
    dai_hud_declare(context, state().doc, DAI_INVALID_NODE, "", resolve_words, nullptr);
    for (dai_node node : state().lights.screens) {
        const dai_node_desc *record = dai_doc_peek(state().doc, node);
        if (!record || !record->screen) continue;
        const dai_node_desc &r = *record;
        uint32_t width = 0, height = 0;
        screen_size(r, &width, &height);
        context.set_view(r.name, (float)width, (float)height);
        dai_hud_declare(context, state().doc, node, r.name, resolve_words, nullptr);
    }
}

}  // namespace

daiui::Host host_of(GameUi &ui) {
    daiui::Host host;
    host.text = [](const std::string &text, const daiui::Value *args) { return translate(text, args); };
    host.image = [&ui](const std::string &path) { return picture(ui, path); };
    host.texture = [&ui](const uint8_t *rgba, uint32_t w, uint32_t h) {
        if (!state().renderer) return 0u;
        ui.textures.push_back(dai_render_texture_create(state().renderer, rgba, w, h, 0));
        return (uint32_t)ui.textures.back();
    };
    host.font_file = [](const std::string &family) { return asset_bytes("assets/fonts/" + family); };
    return host;
}

namespace {

// Half of what the book of fonts holds (uikit/fonts.cpp): sizes that come and go with the
// window must not fill it for good.
const size_t MOST_ATLASES_KEPT = 24;

// What a new UI and a new run both start from.
void open_player_view(daiui::Context &context) {
    const State &g = state();
    const float w = g.view_width > 0 ? g.view_width : 1920, h = g.view_height > 0 ? g.view_height : 1080;
    context.set_view("", w, h);
    load_style(context);
}

// A run reads its pictures anew: their files may have changed.
void release_pictures(GameUi &ui) {
    for (const auto &entry : ui.pictures) {
        const dai_texture texture = (dai_texture)entry.second.texture;
        if (!texture) continue;
        dai_render_texture_destroy(state().renderer, texture);
        ui.textures.erase(std::find(ui.textures.begin(), ui.textures.end(), texture));
    }
    ui.pictures.clear();
}

}  // namespace

GameUi &game_ui() {
    State &g = state();
    if (!g.ui) {
        g.ui = std::make_shared<GameUi>();
        g.ui->context.reset(new daiui::Context(host_of(*g.ui)));
        open_player_view(*g.ui->context);
    }
    return *g.ui;
}

void load_style(daiui::Context &context) {
    context.reset_style();
    const std::string sheet = asset_bytes("assets/ui.fss");
    std::string error;
    if (!sheet.empty() && !context.add_style(sheet, &error)) log("assets/ui.fss: %s", error.c_str());
}

dai_script_ui_host ui_script_host() {
    GameUi &ui = game_ui();
    dai_script_ui_host host;
    host.context = ui.context.get();
    host.inbox = &ui.inbox;
    host.screen = screen_exists;
    return host;
}

void ui_after_scripts(double dt) {
    GameUi &ui = game_ui();
    declare_scene_hud(ui);
    ui.context->commit(dt);
    ui.committed = true;
    // an action nobody asked for this tick is not saved up for a later menu
    ui.inbox.clear();
}

void release_ui() { state().ui.reset(); }

// The font atlases stay: rasterising them again held up the first pictures of every scene.
void forget_ui_run() {
    GameUi *ui = state().ui.get();
    if (!ui) return;
    release_pictures(*ui);
    if (ui->textures.size() > MOST_ATLASES_KEPT) {
        release_ui();
        return;
    }
    ui->context->start_over();
    open_player_view(*ui->context);
    ui->inbox.clear();
    ui->keys_held = 0;
    ui->pointer_x = ui->pointer_y = 0;
    ui->pointer_used = ui->committed = false;
}

// Pictures and font atlases live in the renderer and go with their UI.
GameUi::~GameUi() {
    for (dai_texture texture : textures) dai_render_texture_destroy(state().renderer, texture);
}

void set_picture_size(int w, int h) {
    state().view_width = (float)w;
    state().view_height = (float)h;
    if (state().ui) state().ui->context->set_view("", (float)w, (float)h);
}

UiPicture lay_out_ui(dai_node screen, float w, float h) {
    UiPicture out;
    if (!state().doc) return out;
    GameUi &ui = game_ui();
    std::string name;
    dai_node_desc r{};
    if (screen != DAI_INVALID_NODE && dai_doc_get(state().doc, screen, &r) == DAI_OK) name = r.name;
    auto mark = std::chrono::high_resolution_clock::now();
    ui.context->set_view(name, w, h);
    // a still picture before the first tick: nothing but the scene's own HUD exists yet
    if (!ui.committed) ui_after_scripts(0);
    for (const daiui::Batch &b : ui.context->paint(name)) {
        out.vertices.insert(out.vertices.end(), b.vertices.begin(), b.vertices.end());
        out.counts.push_back((uint32_t)b.vertices.size());
        out.textures.push_back((dai_texture)b.texture);
    }
    state().times.ui_paint += since_ms(&mark);
    return out;
}

// An empty picture is sent too: the renderer keeps the last one until it is told.
void draw_ui(const UiPicture &ui) {
    dai_render_ui(state().renderer, ui.vertices.data(), (uint32_t)ui.vertices.size(), ui.counts.data(),
                  ui.textures.data(), (uint32_t)ui.counts.size());
}

}  // namespace daigame
