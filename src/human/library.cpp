#include "library.hpp"

#include "pack_build.hpp"

#include "../dai_file.hpp"

#include <algorithm>
#include <filesystem>

namespace daihuman {

namespace {

const char *const BODY = "makehuman_core";
const char *const MORE[] = { "faceunits01", "visemes02", "animal01" };

/* The archives' sizes are part of the name: other data makes another file. */
std::string pack_file() {
    const std::string folder = cache_folder();
    if (folder.empty()) return "";
    uintmax_t mark = 0;
    std::error_code failed;
    for (const char *name : { BODY, MORE[0], MORE[1], MORE[2] }) {
        const uintmax_t size = std::filesystem::file_size(std::filesystem::u8path(folder + "/" + name + ".zip"), failed);
        mark = mark * 1000003 + (failed ? 0 : size);
    }
    return folder + "/body-" + std::to_string(mark) + ".pack";
}

} // namespace

void Library::note(const std::string &name) {
    if (std::find(used_.begin(), used_.end(), name) == used_.end()) used_.push_back(name);
}

const Archive *Library::archive(const std::string &name, std::string *why) {
    note(name);
    std::unique_ptr<Archive> &slot = open_[name];
    if (slot) return slot.get();
    const Published *from = find_published(name);
    if (!from) { if (why) *why = "no archive is named " + name; return nullptr; }
    std::unique_ptr<Archive> fresh(new Archive);
    if (!fetch_archive(*from, fetch_, fresh.get(), why)) return nullptr;
    slot = std::move(fresh);
    return slot.get();
}

const Pack *Library::pack(std::string *why) {
    if (pack_) return pack_.get();
    note(BODY);
    for (const char *name : MORE) note(name);
    std::unique_ptr<Pack> fresh(new Pack);
    Bytes file;
    if (!pack_file().empty() && daifile::read(pack_file().c_str(), &file) && read_pack(file, fresh.get())) {
        pack_ = std::move(fresh);
        return pack_.get();
    }
    *fresh = Pack();
    std::vector<const Archive *> more;
    const Archive *core = archive(BODY, why);
    if (!core) return nullptr;
    for (const char *name : MORE) {
        more.push_back(archive(name, why));
        if (!more.back()) return nullptr;
    }
    if (!build_pack(*core, more, fresh.get(), why)) return nullptr;
    const std::string path = pack_file();
    file = write_pack(*fresh);
    if (!path.empty()) keep_file(path, file);
    pack_ = std::move(fresh);
    return pack_.get();
}

} // namespace daihuman
