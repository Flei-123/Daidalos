// check - a project's own tests: command lists with expectations, stored in
// <project>/checks/*.json and run through the same registry as everything else.
//
//   {"steps": [{"cmd": "sim.step", "args": {"ticks": 60}},
//              {"cmd": "state.query", "args": {"nodes": ["Ball"]},
//               "expect": {"nodes.0.pos.1": {"lt": 1.0}}},
//              {"cmd": "scene.set", "args": {"node": "x"}, "expect_error": "E_NOT_FOUND"}]}
#include "../scene_file.hpp"
#include "../text_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <dirent.h>

namespace daiagent {
namespace {

const double EQUAL_TOLERANCE = 1e-3;

// "nodes.0.pos.1" walks objects by key and arrays by index.
const daijson::Value *walk(const daijson::Value *v, const std::string &path) {
    size_t start = 0;
    while (v && start <= path.size()) {
        const size_t dot = path.find('.', start);
        const std::string part = path.substr(start, dot == std::string::npos ? dot : dot - start);
        v = v->type == daijson::Value::ARRAY ? v->at((size_t)std::atoi(part.c_str())) : v->get(part.c_str());
        if (dot == std::string::npos) return v;
        start = dot + 1;
    }
    return v;
}

bool equal(const daijson::Value *want, const daijson::Value *got) {
    if (want->type == daijson::Value::NUMBER)
        return got->type == daijson::Value::NUMBER &&
               std::fabs(want->number - got->number) <= EQUAL_TOLERANCE;
    return Json::from(want).dump() == Json::from(got).dump();
}

// {"gt":x} / {"lt":y} bounds, or a value to equal. Empty string = it holds.
std::string expectation(const std::string &path, const daijson::Value *want, const daijson::Value *data) {
    const daijson::Value *got = walk(data, path);
    if (!got) return path + " is missing";
    const std::string shown = path + " = " + Json::from(got).dump();
    if (want->type != daijson::Value::OBJECT)
        return equal(want, got) ? std::string() : shown + ", expected " + Json::from(want).dump();
    const daijson::Value *gt = want->get("gt"), *lt = want->get("lt");
    if (gt && !(got->type == daijson::Value::NUMBER && got->number > gt->number))
        return shown + ", expected > " + Json(gt->number).dump();
    if (lt && !(got->type == daijson::Value::NUMBER && got->number < lt->number))
        return shown + ", expected < " + Json(lt->number).dump();
    return std::string();
}

// Every step works on the checked project unless it names another.
Result run_step(const daijson::Value *step, const std::string &project) {
    const std::string name = step->str_at("cmd");
    const Command *command = find_command(name);
    Json args = step->get("args") ? Json::from(step->get("args")) : Json::object();
    const daijson::Value *given = step->get("args");
    bool takes_project = false;
    if (command)
        for (const Param &p : command->params) takes_project |= std::string(p.name) == "project";
    if (takes_project && !(given && given->get("project"))) args.set("project", project);
    const std::string text = args.dump();
    daijson::Document doc;
    std::string error;
    if (!doc.parse(text.data(), text.size(), &error)) return Result::fail(code::BAD_PARAM, error);
    return dispatch(name, doc.root());
}

std::string judge(const daijson::Value *step, const Result &result) {
    const std::string expected_error = step->str_at("expect_error");
    if (!expected_error.empty())
        return result.error_code == expected_error ? std::string()
                   : "expected error " + expected_error + ", got " + (result.ok ? "success" : result.error_code);
    if (!result.ok) return result.error_code + ": " + result.message;
    const daijson::Value *expect = step->get("expect");
    if (!expect) return std::string();
    const std::string text = result.data.dump();
    daijson::Document doc;
    std::string error;
    if (!doc.parse(text.data(), text.size(), &error)) return error;
    for (const daijson::Member &m : expect->members) {
        std::string problem = expectation(m.key, m.value, doc.root());
        if (!problem.empty()) return problem;
    }
    return std::string();
}

// "" when every step holds, else what broke and where.
std::string run_file(const std::string &path, const std::string &project) {
    std::string text, error;
    if (!read_text(path, &text)) return "cannot read " + path;
    daijson::Document doc;
    if (!doc.parse(text.data(), text.size(), &error)) return "not JSON: " + error;
    const daijson::Value *steps = doc.root()->get("steps");
    if (!steps || !steps->size()) return "no steps";
    stop_session();                 // every file starts from a fresh run
    for (size_t i = 0; i < steps->size(); ++i) {
        const daijson::Value *step = steps->at(i);
        const std::string problem = judge(step, run_step(step, project));
        if (!problem.empty())
            return "step " + std::to_string(i) + " (" + step->str_at("cmd") + "): " + problem;
    }
    return std::string();
}

std::vector<std::string> check_files(const std::string &dir, const std::string &only) {
    std::vector<std::string> names;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.size() < 6 || name.substr(name.size() - 5) != ".json") continue;
            if (only.empty() || name == only || name == only + ".json") names.push_back(name);
        }
        closedir(d);
    }
    std::sort(names.begin(), names.end());
    return names;
}

Result check(const Args &args) {
    SceneRef ref;
    Result result = resolve_scene(args, &ref);
    if (!result.ok) return result;
    const std::string dir = ref.project + "/checks";
    const std::vector<std::string> files = check_files(dir, args.str("name"));
    if (files.empty()) return Result::fail(code::NOT_FOUND, "no check files in " + dir);
    Json failures = Json::array();
    for (const std::string &file : files) {
        const std::string problem = run_file(dir + "/" + file, ref.project);
        if (problem.empty()) continue;
        Json failure = Json::object();
        failure.set("check", file).set("problem", problem);
        failures.push(failure);
    }
    stop_session();
    Json out = Json::object();
    out.set("passed", files.size() - failures.size()).set("failed", failures.size());
    if (!failures.size()) return Result::success(out);
    out.set("failures", failures);
    Result failed = Result::fail(code::CHECK_FAILED,
                                 std::to_string(failures.size()) + " check(s) failed");
    failed.data = out;
    return failed;
}

void register_check_commands() {
    add_command({ "check", "Runs the project's checks (checks/*.json).",
                  { { "project", STRING, false, "project directory" },
                    { "name", STRING, false, "only this check file" } },
                  check, true });
}

DAI_COMMAND_MODULE(register_check_commands)

}  // namespace
}  // namespace daiagent
