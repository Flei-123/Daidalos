// The published zip files: where they come from, and one file out of one of them.
#ifndef DAI_HUMAN_ARCHIVE_HPP
#define DAI_HUMAN_ARCHIVE_HPP

#include "../assetlib/source.hpp"
#include "../dai_zip.hpp"

#include <map>
#include <string>
#include <vector>

namespace daihuman {

using Bytes = std::vector<uint8_t>;

/* What is known about a published archive. Its pictures and meshes are CC0; items
 * that say otherwise are not in the catalogue. */
struct Published {
    const char *name, *title, *url, *authors;
};
const std::vector<Published> &published();
const Published *find_published(const std::string &name);

class Archive {
public:
    bool open(Bytes file, std::string *why);
    /* Names are keys in here and never become paths. */
    bool read(const std::string &name, Bytes *out, std::string *why) const;
    bool has(const std::string &name) const { return entries_.count(name) != 0; }
    /* Names that begin with `folder` and end with `ending`, sorted. */
    std::vector<std::string> names(const std::string &folder, const std::string &ending) const;

private:
    Bytes file_;
    std::map<std::string, daizip::Entry> entries_;
};

/* From the user's cache; what is missing there is downloaded first. */
bool fetch_archive(const Published &from, const daiasset::Fetch &fetch, Archive *out, std::string *why);

/* Renamed into place, so that a second process never reads half a file. */
void keep_file(const std::string &path, const Bytes &file);

/* The folder all of it lies in, "" without a home for caches. */
std::string cache_folder();

} // namespace daihuman

#endif
