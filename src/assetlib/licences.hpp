// assets/library/licences.json: every asset a project took from a library, with
// its licence and what is needed to fetch it again. It lies in assets/, so an
// exported game carries it along.
#ifndef DAI_ASSETLIB_LICENCES_HPP
#define DAI_ASSETLIB_LICENCES_HPP

#include "source.hpp"

#include "../dai_json_write.hpp"

namespace daiasset {

/* Enough for a prop that fills the picture; a scan has a hundred times that. */
const size_t DEFAULT_TRIANGLES = 40000;

struct Entry {
    std::string source, id, name, authors, licence, licence_url, page;
    Kind   kind = Kind::SURFACE;
    int    resolution_k = 2;
    double tile_m = 0, relief_m = 0;
    size_t triangles = DEFAULT_TRIANGLES;  /* the budget a model was imported with */
    bool   graph = false;                  /* a .daitex was written too */
    std::vector<std::string> files;        /* relative to its folder */

    std::string folder() const { return "library/" + source + "/" + id; }     /* inside assets/ */
};

class Licences {
public:
    explicit Licences(const std::string &project) : assets_(project + "/assets/") {}
    /* A project without the file has an empty list. */
    bool load(std::string *why);
    bool save(std::string *why) const;

    const std::vector<Entry> &entries() const { return entries_; }
    const Entry *find(const std::string &source, const std::string &id) const;
    void put(const Entry &entry);          /* replaces the one with the same source and id */

    /* Files of an entry that are not on disk. */
    std::vector<std::string> missing(const Entry &entry) const;
    /* Folders in the library that no entry speaks for. */
    std::vector<std::string> unlisted() const;

    std::string path() const { return assets_ + "library/licences.json"; }
    std::string folder(const Entry &entry) const { return assets_ + entry.folder(); }

private:
    std::string assets_;
    std::vector<Entry> entries_;
};

daijson::Json entry_json(const Entry &entry);

} // namespace daiasset

#endif
