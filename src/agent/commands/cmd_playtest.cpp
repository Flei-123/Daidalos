// playtest - a bot plays the scene in several styles and reports what broke.
#include "../playtest_run.hpp"
#include "../text_file.hpp"

namespace daiagent {
namespace {

const uint64_t MAX_PLAYTEST_TICKS = 60 * 60 * 20;     // twenty minutes at 60 Hz

Result wanted_styles(const Args &args, std::vector<PlayStyle> *out) {
    const daijson::Value *list = args.raw("styles");
    if (!list) { *out = { PlayStyle::GOAL, PlayStyle::RANDOM, PlayStyle::IDLE }; return Result(); }
    for (const daijson::Value *item : list->items) {
        PlayStyle style;
        if (!style_named(item->string(), &style))
            return Result::fail(code::BAD_PARAM, "styles are goal, random and idle");
        out->push_back(style);
    }
    return Result();
}

const int MIN_EDGE = 64, MAX_EDGE = 4096;

Result wanted_goals(const Args &args, std::vector<std::string> *out) {
    const daijson::Value *list = args.raw("goals");
    for (size_t i = 0; list && i < list->items.size(); ++i) {
        if (!*list->items[i]->string()) return Result::fail(code::BAD_PARAM, "goals are node names");
        out->push_back(list->items[i]->string());
    }
    return Result();
}

Json run_json(PlayStyle style, const Playthrough &run) {
    const char *const OUTCOMES[] = { "running", "won", "lost" };
    Json out = Json::object();
    out.set("style", style_name(style)).set("outcome", OUTCOMES[(int)run.outcome])
       .set("ticks", run.ticks).set("progress", run.progress);
    if (!run.reason.empty()) out.set("reason", run.reason);
    if (style == PlayStyle::GOAL) out.set("milestones", run.milestones);
    if (run.goals_reached) out.set("goals_reached", (uint64_t)run.goals_reached).set("goals_done", run.goals_done);
    return out;
}

Result playtest(const Args &args) {
    PlaytestSetup setup;
    Result result = resolve_scene(args, &setup.ref);
    if (!result.ok) return result;
    const double ticks = args.num("ticks", 3600);
    if (ticks < 1 || ticks > (double)MAX_PLAYTEST_TICKS) return Result::fail(code::BAD_PARAM, "ticks out of range");
    setup.max_ticks = (uint64_t)ticks;
    setup.seed = (uint32_t)args.integer("seed", 1);
    setup.out_dir = args.str("out");
    setup.width = args.integer("width", setup.width);
    setup.height = args.integer("height", setup.height);
    if (setup.width < MIN_EDGE || setup.height < MIN_EDGE || setup.width > MAX_EDGE || setup.height > MAX_EDGE)
        return Result::fail(code::BAD_PARAM, "width/height must be 64..4096");
    if (!setup.out_dir.empty() && !make_parent_dirs(setup.out_dir + "/"))
        return Result::fail(code::IO, "cannot create " + setup.out_dir);
    result = wanted_goals(args, &setup.goals);
    if (!result.ok) return result;
    std::vector<PlayStyle> styles;
    result = wanted_styles(args, &styles);
    if (!result.ok) return result;

    Findings findings(setup.out_dir);
    Json runs = Json::array(), warnings = Json::array();
    daigame::take_chatty_keys();
    for (PlayStyle style : styles) {
        Playthrough run;
        result = play_through(setup, style, findings, &run);
        stop_session();
        if (!result.ok) return result;
        runs.push(run_json(style, run));
        if (style == PlayStyle::GOAL && !run.knows_goal)
            warnings.push("the game calls no game.player/game.objective, so the bot cannot head for the goal");
    }
    for (const std::string &key : daigame::take_chatty_keys())
        warnings.push("store key '" + key + "' is written to the disk many times a second; called 'scene-" + key + "' it stays in memory");
    Json out = Json::object();
    out.set("runs", runs).set("findings", findings.list()).set("count", findings.list().size())
       .set("warnings", warnings);
    return Result::success(out);
}

void register_playtest_commands() {
    add_command({ "playtest", "A bot plays the scene (goal, random, idle): unreachable, stuck, too hard, too easy, "
                              "errors, budget. The goal bot walks around walls and uses things.",
                  { { "project", STRING, false, "project directory" },
                    { "scene", STRING, false, "scene inside the project" },
                    { "ticks", INTEGER, false, "longest run per style (default 3600)" },
                    { "seed", INTEGER, false, "seed of game and bot (default 1)" },
                    { "styles", ARRAY, false, "of goal, random, idle (default all)" },
                    { "goals", ARRAY, false, "node names to deal with in order (default: game.objective)" },
                    { "out", STRING, false, "directory for a picture and a state file per finding, and a picture per new objective" },
                    { "width", INTEGER, false, "pixels of the pictures (default 640)" },
                    { "height", INTEGER, false, "pixels of the pictures (default 360)" } },
                  playtest, true });
}

DAI_COMMAND_MODULE(register_playtest_commands)

}  // namespace
}  // namespace daiagent
