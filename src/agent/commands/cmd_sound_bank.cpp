// sound.declare - one entry of the project's sound bank that has no recipe:
// switch, layer and chain events, mix states, buses.
#include "../session.hpp"
#include "../studio_bridge.hpp"

#include "dai_audio_control.h"
#include "dai_json.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace daiagent {
namespace {

const char *const EMPTY_BANK =
    "{\"buses\":[{\"name\":\"master\"},{\"name\":\"sfx\",\"parent\":\"master\"},"
    "{\"name\":\"music\",\"parent\":\"master\"},{\"name\":\"ui\",\"parent\":\"master\"}],\"events\":[]}";

std::string read_bank(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return EMPTY_BANK;
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// The list with the entry of this name replaced, or appended.
Json with_entry(const daijson::Value *list, const daijson::Value *entry) {
    const std::string name = entry->str_at("name");
    Json out = Json::array();
    for (size_t i = 0; list && i < list->size(); ++i)
        if (name != list->at(i)->str_at("name")) out.push(Json::from(list->at(i)));
    out.push(Json::from(entry));
    return out;
}

Json changed_bank(const daijson::Value *root, const std::string &list, const daijson::Value *entry) {
    Json out = Json::object();
    for (const daijson::Member &m : root->members)
        if (m.key != list) out.set(m.key, Json::from(m.value));
    out.set(list, with_entry(root->get(list.c_str()), entry));
    return out;
}

// Loads the candidate next to the real bank (samples are relative to it): the
// mixer's own strict loader is the only judge of what is valid.
Result install(const std::string &path, const std::string &text) {
    const std::string candidate = path + ".new";
    std::ofstream(candidate, std::ios::binary) << text << '\n';
    const size_t slash = path.find_last_of('/');
    const std::string root = slash == std::string::npos ? "./" : path.substr(0, slash + 1);
    char why[256] = { 0 };
    dai_audio_backend *mixer = dai_audio_open(candidate.c_str(), root.c_str(), 0, why, sizeof(why));
    std::error_code error;
    if (!mixer) {
        std::filesystem::remove(candidate, error);
        return Result::fail(code::USAGE, std::string("the bank would not load, nothing changed: ") + why);
    }
    dai_audio_close(mixer);
    std::filesystem::rename(candidate, path, error);
    if (error) return Result::fail(code::IO, "cannot write " + path);
    Json reply = Json::object();
    reply.set("bank", path);
    return Result::success(reply);
}

Result sound_declare(const Args &args) {
    const std::string list = args.str("list", "events");
    if (list != "events" && list != "states" && list != "buses")
        return Result::fail(code::USAGE, "list must be events, states or buses");
    const daijson::Value *entry = args.raw("entry");
    if (!entry || entry->type != daijson::Value::OBJECT || !*entry->str_at("name"))
        return Result::fail(code::USAGE, "entry must be an object with a name");
    if (!args.has("bank") && audio_project(args).empty())
        return Result::fail(code::USAGE, "pass project= or bank=");
    const std::string path = audio_path(args, args.str("bank", PROJECT_BANK));
    const std::string text = read_bank(path);
    daijson::Document doc;
    std::string error;
    if (!doc.parse(text.c_str(), text.size(), &error) || !doc.root() || doc.root()->type != daijson::Value::OBJECT)
        return Result::fail(code::IO, path + " is not a bank: " + error);
    return install(path, changed_bank(doc.root(), list, entry).dump());
}

void register_sound_bank_commands() {
    add_command({ "sound.declare",
                  "Adds or replaces a bank entry without a recipe: switch/layers/chain event, mix state, bus "
                  "(aulos/README.md). Refused with the reason when the bank would not load.",
                  { { "project", STRING, false, "project directory (default: DAI_PROJECT)" },
                    { "entry", OBJECT, true, "the entry, with its name" },
                    { "list", STRING, false, "events (default), states or buses" },
                    { "bank", STRING, false, "bank to update (default assets/audio/bank.json)" } },
                  sound_declare, true });
}

DAI_COMMAND_MODULE(register_sound_bank_commands)

}  // namespace
}  // namespace daiagent
