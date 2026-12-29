// motion.import and motion.make: new motions for the library.
#include "../../dai_temp_dir.hpp"
#include "../registry.hpp"
#include "../text_file.hpp"

#include "../../motion/api.hpp"

#include <cstdlib>
#include <filesystem>

namespace daiagent {
namespace {

const double MAX_SECONDS = 10;   /* the generator's own limit */

daimotion::Import import_of(const Args &args) {
    daimotion::Import how;
    how.clip = args.str("clip");
    how.entry.name = args.str("name");
    how.entry.words_en = args.str("words");
    how.entry.words_de = args.str("words_de");
    how.entry.source = args.str("source", "import");
    how.entry.license = args.str("license");
    how.entry.text = args.str("prompt");
    if (args.has("loop")) how.loop = args.flag("loop", false) ? daimotion::Loop::YES : daimotion::Loop::NO;
    how.from = args.num("from", 0);
    how.to = args.num("to", 0);
    how.search_loop = args.flag("find_loop", false);
    how.folder = args.str("library");
    return how;
}

Result imported(const std::string &file, const daimotion::Import &how) {
    std::vector<daimotion::Imported> done;
    std::string error;
    if (!daimotion::import_file(file, how, done, &error)) return Result::fail(code::BAD_PARAM, error);
    Json list = Json::array();
    for (const daimotion::Imported &d : done) {
        Json one = Json::object();
        one.set("name", d.name).set("jitter_deg", d.check.jitter_deg).set("knee_back_deg", d.check.knee_back_deg)
           .set("glide", d.check.glide);
        list.push(one);
    }
    Json out = Json::object();
    out.set("motions", list).set("library", how.folder.empty() ? daimotion::user_library() : how.folder);
    return Result::success(out);
}

Result motion_import(const Args &args) { return imported(args.str("file"), import_of(args)); }

/* The generator is a separate tool with its own Python; the engine needs
 * neither. The text travels in a file, never through the shell. */
Result motion_make(const Args &args) {
    const char *python = std::getenv("DAI_MOTION_PYTHON"), *tool = std::getenv("DAI_MOTION_GENERATOR");
    if (!python || !tool)
        return Result::fail(code::NOT_FOUND, "set DAI_MOTION_PYTHON and DAI_MOTION_GENERATOR "
                                             "(tools/motion_generate/README.md)");
    const double seconds = args.num("seconds", 4);
    if (seconds <= 0 || seconds > MAX_SECONDS) return Result::fail(code::BAD_PARAM, "seconds is above 0, at most 10");
    const dai::TempDir work("dai-motion-make-");
    if (!work.ok()) return Result::fail(code::IO, "no temporary folder");
    const std::string request = work.file("request.json"), bvh = work.file("motion.bvh");
    Json ask = Json::object();
    ask.set("text", args.str("text")).set("seconds", seconds).set("seed", args.integer("seed", 1)).set("out", bvh);
    if (!write_text(request, ask.dump())) return Result::fail(code::IO, "cannot write " + request);
    const std::string command = std::string("\"") + python + "\" \"" + tool + "\" --request \"" + request + "\"";
    if (std::system(command.c_str()) != 0 || !std::filesystem::exists(bvh))
        return Result::fail(code::CHECK_FAILED, "the generator failed, see its output");
    daimotion::Import how = import_of(args);
    how.entry.text = args.str("text");
    how.entry.source = "kimodo";
    if (how.entry.license.empty()) how.entry.license = "NVIDIA Open Model License (generated output)";
    return imported(bvh, how);
}

Result motion_combine(const Args &args) {
    daimotion::Motion legs, upper;
    std::string error;
    if (!daimotion::load_by_name(args.str("legs"), legs, &error) ||
        !daimotion::load_by_name(args.str("upper"), upper, &error))
        return Result::fail(code::NOT_FOUND, error);
    daimotion::Motion both = daimotion::combine(legs, upper);
    both.name = args.str("name");
    daimotion::Entry entry;
    entry.name = both.name;
    entry.words_en = args.str("words");
    entry.words_de = args.str("words_de");
    entry.source = "composed of " + args.str("legs") + " and " + args.str("upper");
    entry.license = args.str("license");
    const std::string folder = args.str("library", daimotion::user_library());
    if (!daimotion::add_to_library(folder, both, entry, &error)) return Result::fail(code::BAD_PARAM, error);
    Json out = Json::object();
    out.set("name", both.name).set("duration", both.duration()).set("library", folder);
    return Result::success(out);
}

void register_motion_make_commands() {
    add_command({ "motion.combine", "A new motion: the legs of one, the body from the spine up of another.",
                  { { "name", STRING, true, "motion name" },
                    { "legs", STRING, true, "motion for hips, legs and travel" },
                    { "upper", STRING, true, "motion for the upper body" },
                    { "license", STRING, true, "licence covering both parts" },
                    { "words", STRING, false, "English keywords" },
                    { "words_de", STRING, false, "German keywords" },
                    { "library", STRING, false, "library folder (default: the user's)" } },
                  motion_combine, true });

    add_command({ "motion.import", "Takes a BVH or GLB animation of any common skeleton into a motion library.",
                  { { "file", STRING, true, ".bvh or .glb" },
                    { "license", STRING, true, "licence of the data" },
                    { "name", STRING, false, "motion name (default: the file's or animation's)" },
                    { "clip", STRING, false, "one animation of a .glb (default: all)" },
                    { "words", STRING, false, "English keywords, space separated" },
                    { "words_de", STRING, false, "German keywords" },
                    { "source", STRING, false, "where it comes from" },
                    { "prompt", STRING, false, "the sentence it was generated from" },
                    { "loop", BOOLEAN, false, "repeats endlessly (default: detected)" },
                    { "find_loop", BOOLEAN, false, "cut to the most seamless window" },
                    { "from", NUMBER, false, "start in seconds" },
                    { "to", NUMBER, false, "end in seconds" },
                    { "library", STRING, false, "library folder (default: the user's)" } },
                  motion_import, true });
    add_command({ "motion.make", "Generates a new motion from an English sentence with an external model.",
                  { { "text", STRING, true, "what the person does" },
                    { "name", STRING, true, "motion name" },
                    { "seconds", NUMBER, false, "length, at most 10 (default 4)" },
                    { "seed", INTEGER, false, "another try (default 1)" },
                    { "license", STRING, false, "licence note" },
                    { "words", STRING, false, "English keywords" },
                    { "words_de", STRING, false, "German keywords" },
                    { "loop", BOOLEAN, false, "repeats endlessly" },
                    { "find_loop", BOOLEAN, false, "cut to the most seamless window" },
                    { "library", STRING, false, "library folder (default: the user's)" } },
                  motion_make, true });
}

DAI_COMMAND_MODULE(register_motion_make_commands)

}  // namespace
}  // namespace daiagent
