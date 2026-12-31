#include "picture_swap.hpp"

#include "../../dai_file.hpp"
#include "../../gputex/cache.hpp"
#include "../../gputex/reference.hpp"
#include "dai_vfs.h"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace daiagent {
namespace {

// The key of the one cache file made from these bytes. Empty for none, and for a picture used
// in two ways: one reference cannot stand for both.
std::string only_key(const std::vector<uint8_t> &source, const fs::path &cache) {
    std::string found;
    std::error_code failed;
    for (const char *purpose : gputex::COMPRESSED_PURPOSES) {
        const std::string key = gputex::cache_key(source.data(), source.size(), purpose);
        if (!fs::exists(cache / (key + ".ktx2"), failed)) continue;
        if (!found.empty()) return std::string();
        found = key;
    }
    return found;
}

bool read_entry(FILE *archive, const dai_pack_entry &entry, std::vector<uint8_t> *out) {
    out->resize(entry.length);
    return !std::fseek(archive, (long)entry.offset, SEEK_SET) &&
           std::fread(out->data(), 1, out->size(), archive) == out->size();
}

bool copy_entries(FILE *archive, const std::vector<dai_pack_entry> &entries, const fs::path &cache, dai_pack *to) {
    std::vector<uint8_t> bytes;
    for (const dai_pack_entry &entry : entries) {
        if (!read_entry(archive, entry, &bytes)) return false;
        const std::string key = only_key(bytes, cache);
        if (!key.empty()) bytes = gputex::write_reference(key);
        if (!dai_pack_add_mem(to, entry.path, bytes.data(), bytes.size())) return false;
    }
    return true;
}

}  // namespace

bool swap_in_references(const std::string &archive, const std::string &cache, std::string *err) {
    char why[256] = { 0 };
    std::vector<dai_pack_entry> entries(dai_pack_read(archive.c_str(), nullptr, nullptr, 0, why, sizeof(why)));
    const uint32_t listed = (uint32_t)entries.size();
    if (!listed || dai_pack_read(archive.c_str(), nullptr, entries.data(), listed, why, sizeof(why)) != listed) {
        *err = why;
        return false;
    }
    const std::string draft = archive + ".part";
    FILE *from = daifile::open(archive.c_str(), "rb");
    dai_pack *to = from ? dai_pack_begin(draft.c_str(), nullptr, why, sizeof(why)) : nullptr;
    bool done = to && copy_entries(from, entries, fs::u8path(cache), to);
    if (to && done) done = dai_pack_end(to, why, sizeof(why)) == DAI_OK;
    else if (to) dai_pack_abort(to);
    if (from) std::fclose(from);
    std::error_code failed;
    if (done) fs::rename(fs::u8path(draft), fs::u8path(archive), failed);
    done = done && !failed;
    if (!done) {
        fs::remove(fs::u8path(draft), failed);
        *err = why[0] ? why : "cannot rewrite " + archive;
    }
    return done;
}

}  // namespace daiagent
