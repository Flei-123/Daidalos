#include "archive.hpp"

#include "../dai_cache_dir.hpp"
#include "../dai_file.hpp"

#include <cstdio>
#include <filesystem>

namespace daihuman {

namespace {

const size_t MAX_FILE = (size_t)64 << 20;      /* the largest picture in them is a tenth of that */

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

/* The repository's archive puts everything below one folder named after the commit. */
std::string without_root(const std::string &name) {
    const std::string marker = "makehuman/data/";
    const size_t at = name.find(marker);
    return at == std::string::npos ? name : name.substr(at + marker.size());
}

#define PACK(name, title, authors) { name, title, "https://files.makehumancommunity.org/asset_packs/" name "/" name "_cc0.zip", authors }

} // namespace

const std::vector<Published> &published() {
    static const char *const TEAM = "Data Collection AB, Joel Palmius, Jonas Hauquier";
    static const std::vector<Published> all = {
        { "makehuman_core", "MakeHuman base mesh, shapes and weights",
          "https://codeload.github.com/makehumancommunity/makehuman/zip/a8bc2d54ff0ac92e78ff71431b1023eda42bf482", TEAM },
        { "faceunits01", "ARKit face shapes", "https://files.makehumancommunity.org/functional/faceunits01.zip", "Mika Suominen" },
        { "visemes02", "Mouth shapes of speech", "https://files.makehumancommunity.org/functional/visemes02.zip", "Mika Suominen" },
        PACK("makehuman_system_assets", "MakeHuman system assets", TEAM),
        PACK("animal01", "Animal shapes", "culturalibre, Elvaerwyn, JALdMIC, titleknown"),
        PACK("bodyparts01", "Horns", "culturalibre"),
        PACK("bodyparts05", "Beards", "culturalibre, grinsegold, RehmanPolanski, WDG"),
        PACK("glasses01", "Glasses", "EWS, frankyaye, kwnet_at, spamrakuen, MargaretToigo"),
        PACK("gloves01", "Gloves", "culturalibre, learning, MargaretToigo"),
        PACK("hair01", "Hair", "Cortu, culturalibre, Elvaerwyn, Faydaen, littleright, punkduck, RehmanPolanski, MargaretToigo"),
        PACK("hats01", "Hats", "Aethelraed_Unraed, Joel Palmius, jujube"),
        PACK("hats02", "Helmets", "culturalibre, grinsegold, javherre, MrGreaterThan"),
        PACK("masks01", "Masks", "culturalibre, Joel Palmius"),
        PACK("pants01", "Trousers", "Cortu, MargaretToigo"),
        PACK("shirts01", "Shirts", "Elvaerwyn, Joel Palmius, namuhekam, MargaretToigo"),
        PACK("shoes01", "Shoes", "Cortu, culturalibre, grinsegold, scailman, MargaretToigo"),
        PACK("skins01", "Skins, women", "callharvey3d, CutOff3D, darthfurby, OnlyTheGhosts, MargaretToigo"),
        PACK("skins02", "Skins, men", "Ken1138, Mindfront, OnlyTheGhosts, RehmanPolanski, MargaretToigo"),
        PACK("suits01", "Suits", "MargaretToigo"),
        PACK("suits02", "Costumes", "culturalibre, Donitz, joachip, MatCreator, RehmanPolanski, TheGreatEngineer"),
        PACK("underwear04", "Socks", "Joel Palmius, MargaretToigo"),
    };
    return all;
}

#undef PACK

const Published *find_published(const std::string &name) {
    for (const Published &p : published()) if (name == p.name) return &p;
    return nullptr;
}

bool Archive::open(Bytes file, std::string *why) {
    file_ = std::move(file);
    std::vector<daizip::Entry> entries;
    if (!daizip::read(file_.data(), file_.size(), &entries, why)) return false;
    for (const daizip::Entry &e : entries) entries_[without_root(e.name)] = e;
    return true;
}

bool Archive::read(const std::string &name, Bytes *out, std::string *why) const {
    const auto found = entries_.find(name);
    if (found == entries_.end()) return fail(why, "the archive has no " + name);
    return daizip::unpack(found->second, MAX_FILE, out, why);
}

std::vector<std::string> Archive::names(const std::string &folder, const std::string &ending) const {
    std::vector<std::string> out;
    for (auto at = entries_.lower_bound(folder); at != entries_.end(); ++at) {
        const std::string &name = at->first;
        if (name.compare(0, folder.size(), folder) != 0) break;
        if (name.size() >= ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0)
            out.push_back(name);
    }
    return out;
}

void keep_file(const std::string &path, const Bytes &file) {
    std::error_code failed;
    std::filesystem::create_directories(std::filesystem::u8path(path).parent_path(), failed);
    const std::string part = path + ".part";
    if (daifile::write(part.c_str(), file.data(), file.size()))
        std::filesystem::rename(std::filesystem::u8path(part), std::filesystem::u8path(path), failed);
}

std::string cache_folder() { return daicache::user_dir("people"); }

bool fetch_archive(const Published &from, const daiasset::Fetch &fetch, Archive *out, std::string *why) {
    const std::string folder = cache_folder(), path = folder + "/" + from.name + ".zip";
    Bytes file;
    if (!folder.empty() && daifile::read(path.c_str(), &file)) {
        std::string damaged;
        if (out->open(std::move(file), &damaged)) return true;
        std::fprintf(stderr, "human: %s is damaged (%s), downloading it again\n", path.c_str(), damaged.c_str());
    }
    std::fprintf(stderr, "human: downloading %s once, from %s\n", from.title, from.url);
    *out = Archive();
    file.clear();
    if (!fetch(from.url, &file, why)) return false;
    if (!folder.empty()) keep_file(path, file);
    return out->open(std::move(file), why);
}

} // namespace daihuman
