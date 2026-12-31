// light.* - bakes the light of a scene. See docs/LIGHTING.md.
#include "../light_stage.hpp"
#include "../session.hpp"
#include "../sim_input.hpp"
#include "../text_file.hpp"

namespace daiagent {
namespace {

std::string light_file(const SceneRef &ref) { return dailight::light_path(ref.path()); }

// What lies next to the scene. An empty one (key 0) when there is none that this
// version can read. Returns its size.
size_t read_stored(const SceneRef &ref, dailight::BakedLight *out) {
    std::string bytes, error;
    if (read_text(light_file(ref), &bytes) &&
        dailight::read_light(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), out, &error))
        return bytes.size();
    *out = dailight::BakedLight();
    return 0;
}

// `settings` holds those of the last bake; what the call names replaces them.
Result read_settings(const Args &args, dailight::BakeSettings *settings) {
    settings->texels_per_metre = (float)args.num("density", settings->texels_per_metre);
    settings->probe_spacing = (float)args.num("probe_spacing", settings->probe_spacing);
    const int samples = args.integer("samples", (int)settings->samples);
    const int bounces = args.integer("bounces", (int)settings->bounces);
    if (settings->texels_per_metre <= 0 || settings->probe_spacing < 0 || samples < 1 || bounces < 0)
        return Result::fail(code::BAD_PARAM, "density and samples must be above 0, the others not below");
    settings->samples = (uint32_t)samples;
    settings->bounces = (uint32_t)bounces;
    return Result();
}

// The scene as it is loaded: behaviours have run their init(), nothing more.
Result gather(const SceneRef &ref, const dailight::BakeSettings &settings, dailight::BakeScene *out) {
    Result started = start_session(ref, 1, 0, 0);
    if (!started.ok) return started;
    if (!daigame::renderer()) return Result::fail(code::RENDER, session().render_error);
    // the first picture is what puts materials and blockout shapes on
    if (!daigame::render_frame(daigame::game_camera(), 1.0f, false))
        return Result::fail(code::RENDER, dai_render_last_error(daigame::renderer()));
    *out = gather_bake_scene(settings);
    return Result();
}

// Everything both commands start with.
struct Work {
    SceneRef ref;
    dailight::BakedLight stored;
    size_t stored_bytes = 0;
    dailight::BakeScene scene;

    Result open(const Args &args) {
        Result result = resolve_scene(args, &ref);
        if (!result.ok) return result;
        stored_bytes = read_stored(ref, &stored);
        dailight::BakeSettings settings = stored.settings;
        result = read_settings(args, &settings);
        return result.ok ? gather(ref, settings, &scene) : result;
    }
    bool fresh() const { return stored.key == dailight::bake_key(scene); }
};

Json describe(const SceneRef &ref, const dailight::BakedLight &light, size_t bytes) {
    Json out = Json::object();
    out.set("light", light_file(ref)).set("bytes", bytes).set("pieces", light.parts.size())
       .set("page_size", light.page_size).set("pages", light.pages).set("probes", light.probes.size())
       .set("probe_spacing", light.probes.spacing);
    Json groups = Json::array();
    for (const dailight::LightGroup &g : light.groups) groups.push(g.name);
    out.set("groups", groups);
    // what the groups add on the GPU: a layer of the light map and a probe grid each
    const size_t each = (size_t)light.page_size * light.page_size * light.pages * 4 + light.probes.size() * 24;
    out.set("group_bytes", (uint64_t)(each * light.groups.size()));
    return out;
}

Json skipped_json(const dailight::BakeScene &scene, const dailight::BakeReport &report) {
    Json out = Json::array();
    for (const dailight::BakeSkip &s : report.skipped) {
        const dailight::LitPart &at = scene.objects[s.object].identity;
        out.push(Json::object().set("node", daigame::node_name(at.node)).set("part", at.part).set("reason", s.reason));
    }
    return out;
}

Result light_bake(const Args &args) {
    Work work;
    Result opened = work.open(args);
    if (!opened.ok) return opened;
    if (work.fresh() && !args.flag("force", false))
        return Result::success(describe(work.ref, work.stored, work.stored_bytes).set("baked", false));
    dailight::BakedLight light;
    dailight::BakeReport report;
    std::string error;
    if (!dailight::bake(work.scene, &light, &report, &error)) return Result::fail(code::CHECK_FAILED, error);
    const std::vector<uint8_t> bytes = dailight::write_light(light);
    const std::string path = light_file(work.ref);
    if (!write_text(path, std::string(bytes.begin(), bytes.end()))) return Result::fail(code::IO, "cannot write " + path);
    stop_session();     // it shows the old light
    Json out = describe(work.ref, light, bytes.size());
    out.set("baked", true).set("triangles", report.triangles).set("texels", report.texels)
       .set("lamps", work.scene.lamps.size()).set("seconds", report.seconds)
       .set("skipped", skipped_json(work.scene, report));
    return Result::success(out);
}

Result light_status(const Args &args) {
    Work work;
    Result opened = work.open(args);
    if (!opened.ok) return opened;
    if (!work.stored.key)
        return Result::success(Json::object().set("light", light_file(work.ref)).set("state", "missing"));
    return Result::success(describe(work.ref, work.stored, work.stored_bytes).set("state", work.fresh() ? "fresh" : "stale"));
}

std::vector<Param> light_params() {
    return { { "project", STRING, false, "project directory (default: the running session or DAI_PROJECT)" },
             { "scene", STRING, false, "scene inside the project (default: the startup scene)" },
             { "density", NUMBER, false, "light-map texels per metre (default: as last time, else 10)" },
             { "samples", INTEGER, false, "rays per texel for the last bounce (default: as last time, else 256)" },
             { "bounces", INTEGER, false, "how often light is thrown back (default: as last time, else 4)" },
             { "probe_spacing", NUMBER, false, "metres between light probes (default: as last time, else 0 = by the size of the scene)" } };
}

void register_light_commands() {
    add_command({ "light.bake", "Computes light maps and light probes of a scene into <scene>.light.",
                  join_params(light_params(), { { "force", BOOLEAN, false, "bake even when nothing changed" } }),
                  light_bake, true });
    add_command({ "light.status", "Whether the baked light still fits the scene: fresh, stale or missing.",
                  light_params(), light_status, true });
}

DAI_COMMAND_MODULE(register_light_commands)

}  // namespace
}  // namespace daiagent
