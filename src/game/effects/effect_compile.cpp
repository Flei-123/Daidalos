#include "effect_shaders.hpp"

#include "dai_render.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace daigame {
namespace {

namespace fs = std::filesystem;

const char *const COMPILER = "glslangValidator";

std::string read_text(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

// The shell gets the paths: nothing in them may end the quotes.
bool quotable(const std::string &path) { return path.find_first_of("\"`$\n") == std::string::npos; }

bool run_compiler(const fs::path &frag, const fs::path &out, const fs::path &log) {
    const std::string command = std::string(COMPILER) + " -V -S frag -o \"" + out.string() + "\" \"" + frag.string()
                              + "\" > \"" + log.string() + "\" 2>&1";
    return std::system(command.c_str()) == 0;
}

} // namespace

bool effect_compiler_present() {
#ifdef _WIN32
    static const bool present = std::system("where glslangValidator >NUL 2>&1") == 0;
#else
    static const bool present = std::system("command -v glslangValidator >/dev/null 2>&1") == 0;
#endif
    return present;
}

bool compile_effect(const std::string &source, std::string *error) {
    const auto fail = [&](const std::string &why) { if (error) *error = why; return false; };
    if (!quotable(source)) return fail("a shader path with quotes, $ or ` is not taken");
    if (!effect_compiler_present()) return fail(std::string(COMPILER) + " is not installed (Vulkan SDK / glslang-tools)");
    const std::string game = read_text(source);
    if (game.empty()) return fail(source + " is empty or cannot be read");
    std::vector<char> whole(dai_render_effect_source(game.c_str(), nullptr, 0) + 1);
    dai_render_effect_source(game.c_str(), whole.data(), whole.size());

    const fs::path out = fs::path(source).replace_extension(".spv");
    const fs::path frag = out.string() + ".frag", fresh = out.string() + ".new", log = out.string() + ".log";
    std::ofstream(frag, std::ios::binary) << whole.data();
    const bool built = run_compiler(frag, fresh, log);
    std::string said = read_text(log);
    // the compiler names its temporary input; the author knows the file he wrote
    for (size_t at; (at = said.find(frag.string())) != std::string::npos; ) said.replace(at, frag.string().size(), source);
    std::error_code ignored;
    fs::remove(frag, ignored);
    fs::remove(log, ignored);
    if (!built) { fs::remove(fresh, ignored); return fail(said); }
    // an unchanged file keeps its date: nothing to commit or to pack anew
    if (read_text(fresh) == read_text(out)) fs::remove(fresh, ignored);
    else fs::rename(fresh, out, ignored);
    return ignored ? fail("cannot write " + out.string()) : true;
}

} // namespace daigame
