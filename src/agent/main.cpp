// build/dai - the single way an agent drives the engine, by command line or as a
// long running process (tools/dai_mcp.py speaks to that one).
//
//   dai <command> [key=value ...] [--verbose]     one call, one JSON answer
//   dai <command> '{"key": value}'                the same with a JSON object
//   dai serve                                     JSON lines on stdin/stdout
//   dai help [command]                            for people
//   dai docs                                      docs/AGENT_API.md
//   dai manifest                                  api/ACTIONS
//   dai --version                                 the release, as plain text
#include "daidalos.h"
#include "protocol.hpp"
#include "session.hpp"

#include <cstdlib>
#include <iostream>

namespace daiagent {
namespace {

const int EXIT_FAILED = 1, EXIT_USAGE = 2;

std::string help_text(const std::string &name) {
    if (const Command *c = find_command(name)) {
        std::string out = std::string(c->name) + " - " + c->summary + "\n";
        for (const Param &p : c->params)
            out += std::string("  ") + p.name + (p.required ? "*" : "") + "  " + p.help + "\n";
        return out;
    }
    std::string out = "usage: dai <command> [key=value ...] | serve | help [command] | docs | --version\n\n";
    for (const Command &c : commands()) out += std::string("  ") + c.name + " - " + c.summary + "\n";
    return out;
}

const Param *param_of(const Command *command, const std::string &name) {
    if (!command) return nullptr;
    for (const Param &p : command->params)
        if (name == p.name) return &p;
    return nullptr;
}

// Values that read as JSON are JSON; string parameters stay as typed.
Json argument_value(const Param *param, const std::string &text) {
    if (param && param->type == STRING) return Json(text);
    daijson::Document doc;
    std::string error;
    if (doc.parse(text.data(), text.size(), &error)) return Json::from(doc.root());
    return Json(text);
}

int run_command(int argc, char **argv) {
    const std::string name = argv[1];
    const Command *command = find_command(name);
    Json args = Json::object();
    bool verbose = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--verbose") { verbose = true; continue; }
        const size_t eq = a.find('=');
        if (!a.empty() && a[0] == '{') {
            args = argument_value(nullptr, a);
        } else if (eq != std::string::npos && eq > 0) {
            const std::string key = a.substr(0, eq);
            args.set(key, argument_value(param_of(command, key), a.substr(eq + 1)));
        } else {
            reply(Result::fail(code::USAGE, "arguments are key=value, got '" + a + "'"), nullptr, false);
            return EXIT_USAGE;
        }
    }
    const std::string text = args.dump();
    daijson::Document doc;
    std::string error;
    if (!doc.parse(text.data(), text.size(), &error)) {
        reply(Result::fail(code::USAGE, error), nullptr, false);
        return EXIT_USAGE;
    }
    const Result result = dispatch(name, doc.root());
    reply(result, nullptr, verbose);
    if (result.ok) return 0;
    return result.error_code == code::UNKNOWN_COMMAND ? EXIT_USAGE : EXIT_FAILED;
}

int serve() {
    std::string line;
    while (std::getline(std::cin, line))
        if (!line.empty()) serve_line(line);
    return 0;
}

int run(int argc, char **argv) {
    const std::string first = argc > 1 ? argv[1] : "help";
    if (first == "help" || first == "--help" || first == "-h") {
        print_out(help_text(argc > 2 ? argv[2] : ""));
        return 0;
    }
    if (first == "--version") { print_out("dai " DAI_VERSION "\n"); return 0; }
    if (first == "docs") { print_out(api_markdown()); return 0; }
    if (first == "manifest") { print_out(api_manifest()); return 0; }
    if (first == "serve") return serve();
    return run_command(argc, argv);
}

Result api(const Args &) {
    Json out = Json::object();
    out.set("commands", api_json());
    return Result::success(out);
}

Result version(const Args &) {
    Json out = Json::object();
    out.set("version", DAI_VERSION);
    out.set("engine", dai_version());
    return Result::success(out);
}

void register_api_command() {
    add_command({ "api", "This description of every command and parameter, as JSON.", {}, api });
    add_command({ "version", "The release this engine is.", {}, version });
}

DAI_COMMAND_MODULE(register_api_command)

}  // namespace
}  // namespace daiagent

int main(int argc, char **argv) {
    if (!daiagent::open_protocol()) {
        std::fputs("dai: cannot set up the output channel\n", stderr);
        return 1;
    }
    const int code = daiagent::run(argc, argv);
    daiagent::stop_session();
    return code;
}
