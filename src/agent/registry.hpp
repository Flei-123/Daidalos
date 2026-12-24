// The command registry: the ONE description of what an agent can do. CLI help,
// `api` output, docs/AGENT_API.md and the MCP tool schemas are all generated
// from it.
//
// Adding a command: put a file in src/agent/commands/ (the build picks up every
// *.cpp there), and register it:
//
//   static daiagent::Result run_hello(const daiagent::Args &args) { ... }
//   static void register_hello() {
//       daiagent::add_command({ "hello.say", "Greets someone.",
//           { { "name", daiagent::STRING, true, "who" } }, run_hello });
//   }
//   DAI_COMMAND_MODULE(register_hello)
#ifndef DAI_AGENT_REGISTRY_HPP
#define DAI_AGENT_REGISTRY_HPP

#include "dai_json_write.hpp"

#include <string>
#include <vector>

namespace daiagent {

using daijson::Json;

// Stable: scripts and agents branch on these strings.
namespace code {
constexpr const char *USAGE = "E_USAGE";
constexpr const char *UNKNOWN_COMMAND = "E_UNKNOWN_COMMAND";
constexpr const char *BAD_PARAM = "E_BAD_PARAM";
constexpr const char *NOT_FOUND = "E_NOT_FOUND";
constexpr const char *PROJECT = "E_PROJECT";
constexpr const char *SCENE = "E_SCENE";
constexpr const char *SCRIPT = "E_SCRIPT";
constexpr const char *RENDER = "E_RENDER";
constexpr const char *IO = "E_IO";
constexpr const char *REPLAY_MISMATCH = "E_REPLAY_MISMATCH";
constexpr const char *CHECK_FAILED = "E_CHECK_FAILED";
}  // namespace code

enum ParamType { STRING, NUMBER, INTEGER, BOOLEAN, ARRAY, OBJECT, ANY };

struct Param {
    const char *name;
    ParamType type;
    bool required;
    const char *help;
};

struct Result {
    bool ok = true;
    Json data = Json::object();
    std::string error_code, message;

    static Result success(Json data) { Result r; r.data = std::move(data); return r; }
    static Result fail(const char *code, const std::string &message) {
        Result r; r.ok = false; r.error_code = code; r.message = message; return r;
    }
};

// Validated parameters of one call.
class Args {
public:
    explicit Args(const daijson::Value *object) : object_(object) {}
    const daijson::Value *raw(const char *name) const { return object_ ? object_->get(name) : nullptr; }
    bool has(const char *name) const { return raw(name) && raw(name)->type != daijson::Value::NUL; }
    std::string str(const char *name, const std::string &fallback = "") const;
    double num(const char *name, double fallback) const;
    int integer(const char *name, int fallback) const;
    bool flag(const char *name, bool fallback) const;
    bool vec3(const char *name, dai_vec3 *out) const;   // [x,y,z]
    const daijson::Value *object() const { return object_; }

private:
    const daijson::Value *object_;
};

struct Command {
    const char *name;
    const char *summary;
    std::vector<Param> params;
    Result (*run)(const Args &);
    bool writes = false;    // changes files or the running game
};

void add_command(const Command &command);
const std::vector<Command> &commands();           // sorted by name
const Command *find_command(const std::string &name);
// Unknown names, missing required parameters and wrong types.
Result validate(const Command &command, const daijson::Value *args);
// Runs a command by name with validation; what `serve`, the CLI and checks use.
Result dispatch(const std::string &name, const daijson::Value *args);

Json api_json();
std::string api_markdown();     // docs/AGENT_API.md
std::string api_manifest();     // api/ACTIONS, `manifest 1`

struct CommandModule {
    explicit CommandModule(void (*add)()) { add(); }
};

}  // namespace daiagent

#define DAI_COMMAND_MODULE(fn) static const daiagent::CommandModule fn##_module(fn);

#endif
