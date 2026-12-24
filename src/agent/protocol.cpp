#include "protocol.hpp"

#include "game.hpp"
#include "platform.hpp"

#include <vector>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace daiagent {
namespace {

const size_t MAX_CONSOLE_BYTES = 4000;
const size_t MAX_LOG_LINES = 200;

FILE *g_out = nullptr;              // the real stdout
FILE *g_capture = nullptr;          // what stands in for it
long g_captured = 0;                // bytes already handed out
std::vector<std::string> g_log;

void collect_log(void *, const char *line) {
    if (g_log.size() >= MAX_LOG_LINES) g_log.erase(g_log.begin());
    g_log.push_back(line);
}

// console.log() and friends since the last answer, newest part if long.
std::string take_console() {
    std::fflush(stdout);
    if (!g_capture) return std::string();
    const long end = lseek(1, 0, SEEK_CUR);
    if (end <= g_captured) return std::string();
    long from = g_captured;
    if (end - from > (long)MAX_CONSOLE_BYTES) from = end - (long)MAX_CONSOLE_BYTES;
    std::string text((size_t)(end - from), '\0');
    const long n = read_at(g_capture, &text[0], text.size(), from);
    g_captured = end;
    text.resize(n > 0 ? (size_t)n : 0);
    return text;
}

}  // namespace

bool open_protocol() {
    const int real = dup(1);
    g_out = real >= 0 ? fdopen(real, "w") : nullptr;
    g_capture = open_scratch_file();
    if (!g_out || !g_capture || dup2(fileno(g_capture), 1) < 0) return false;
    daigame::set_log_sink(collect_log, nullptr);
    return true;
}

void print_out(const std::string &text) {
    std::fputs(text.c_str(), g_out);
    std::fflush(g_out);
}

void reply(const Result &result, const daijson::Value *id, bool with_log) {
    Json out = Json::object();
    if (id) out.set("id", Json::from(id));
    out.set("ok", result.ok);
    if (result.ok) {
        out.set("data", result.data);
    } else {
        Json error = Json::object();
        error.set("code", result.error_code).set("message", result.message);
        out.set("error", error);
        if (result.data.size()) out.set("data", result.data);
    }
    const std::string console = take_console();
    if (!console.empty()) out.set("console", console);
    if (with_log) {
        Json log = Json::array();
        for (const std::string &line : g_log) log.push(line);
        out.set("log", log);
    }
    g_log.clear();
    print_out(out.dump() + "\n");
}

bool serve_line(const std::string &line) {
    daijson::Document doc;
    std::string error;
    if (!doc.parse(line.data(), line.size(), &error) || doc.root()->type != daijson::Value::OBJECT) {
        reply(Result::fail(code::USAGE, "a request is one JSON object per line: " + error),
              nullptr, false);
        return false;
    }
    const daijson::Value *root = doc.root();
    const daijson::Value *verbose = root->get("verbose");
    const Result result = dispatch(root->str_at("cmd"), root->get("args"));
    reply(result, root->get("id"), verbose && verbose->boolean);
    return result.ok;
}

}  // namespace daiagent
