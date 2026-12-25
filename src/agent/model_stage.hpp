// A lit ground plane to photograph one glTF model on, outside any game. It goes
// through the engine's own importer and renderer, so a picture also proves the
// round trip.
#ifndef DAI_AGENT_MODEL_STAGE_HPP
#define DAI_AGENT_MODEL_STAGE_HPP

#include "dai_gltf.h"
#include "dai_render.h"

#include <cstdint>
#include <string>
#include <vector>

namespace daiagent {

struct StageShot {
    float yaw, pitch;   // degrees around Y from +Z, and above the horizon
    int   clip;         // -1: bind pose
    float time;
};

class ModelStage {
public:
    ModelStage() = default;
    ModelStage(const ModelStage &) = delete;
    ModelStage &operator=(const ModelStage &) = delete;
    ~ModelStage();

    bool open(const std::string &glb, uint32_t width, uint32_t height, std::string *error);
    // "quality=high occlusion=gtao", see docs/RENDERING.md.
    bool set_effects(const std::string &text, std::string *error);
    // Frames a detail instead of the whole model.
    void focus(dai_vec3 centre, float radius);
    /* 1 fills the picture; further away the coarser levels of detail show. */
    void step_back(float times) { away_ = times; }
    // Renders one picture and reads it back as RGBA.
    bool draw(const StageShot &shot, std::vector<uint8_t> &rgba);

    const dai_model *model() const { return model_; }
    // Of the last picture; -1 when the device cannot measure it.
    double gpu_ms() const { return dai_render_last_gpu_ms(renderer_); }
    // Everything on the stage, which has no pictures of its own.
    double texture_mb() const { return (double)dai_render_texture_bytes(renderer_) / (1024.0 * 1024.0); }
    uint32_t width() const { return dai_render_width(renderer_); }
    uint32_t height() const { return dai_render_height(renderer_); }

private:
    float framing_distance(float yaw, float pitch) const;

    dai_renderer *renderer_ = nullptr;
    dai_model    *model_ = nullptr;
    dai_vec3      centre_{ 0, 0, 0 };
    dai_vec3      half_{ 0, 0, 0 };   // bounding box, zero when framing a detail
    float         radius_ = 1, floor_ = 0, away_ = 1;
    uint32_t      joints_ = 0;
};

}  // namespace daiagent

#endif
