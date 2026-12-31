#include "web_export.hpp"

#include "texture_pack.hpp"

#include "dai_vfs.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace daiagent {
namespace {

Result copy_player(const fs::path &player, const fs::path &folder) {
    std::error_code failed;
    if (!fs::exists(player / "runtime_main.wasm", failed))
        return Result::fail(code::IO, "no web player in " + player.string() + " (build one with tools/web/build_player.sh)");
    fs::create_directories(folder, failed);
    if (!failed)
        fs::copy(player, folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing, failed);
    if (failed) return Result::fail(code::IO, "cannot copy the web player: " + failed.message());
    return Result();
}

}  // namespace

Result export_web(dai_project *project, const WebExport &job, Json *out) {
    const fs::path folder = job.folder;
    Result result = copy_player(job.player, folder);
    if (!result.ok) return result;
    const std::string archive = (folder / "game.dpk").string();
    const dai_boot_config boot = dai_project_boot_config(project);
    char err[256] = { 0 };
    if (!dai_pack_build_from_dir(dai_project_path(project), archive.c_str(), nullptr, &boot, err, sizeof(err)))
        return Result::fail(code::IO, err);
    std::string warning;
    const unsigned textures = pack_textures(job.runtime, archive, folder.string(), &warning);
    std::error_code failed;       // the archive's size is that after textures have replaced pictures
    out->set("game", folder.string()).set("bytes", (unsigned long long)fs::file_size(archive, failed))
        .set("title", boot.title).set("start_scene", boot.scene).set("textures", (unsigned long long)textures);
    if (!warning.empty()) out->set("warning", warning);
    return Result();
}

}  // namespace daiagent
