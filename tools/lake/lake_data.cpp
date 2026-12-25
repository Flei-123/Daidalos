#include "lake_data.hpp"

#include <cstdio>

namespace lake {
namespace {

const uint32_t MOST_ITEMS = 1u << 26;       // larger counts mean a damaged file

class Reader {
public:
    explicit Reader(const std::string &path) : file(std::fopen(path.c_str(), "rb")) {}
    ~Reader() { if (file) std::fclose(file); }
    Reader(const Reader &) = delete;
    Reader &operator=(const Reader &) = delete;

    template <typename T> bool one(T *out) { return file && std::fread(out, sizeof(T), 1, file) == 1; }
    template <typename T> bool many(uint32_t count, std::vector<T> *out) {
        if (!file || count > MOST_ITEMS) return false;
        out->resize(count);
        return std::fread(out->data(), sizeof(T), count, file) == count;
    }

private:
    std::FILE *file;
};

bool load_land(const std::string &path, Land *land) {
    Reader in(path);
    return in.one(&land->samples) && in.one(&land->spacing) && in.one(&land->min_x) && in.one(&land->max_z) &&
           land->samples <= 4097 && in.many(land->samples * land->samples, &land->heights);
}

bool load_trees(const std::string &path, std::vector<Tree> *trees) {
    Reader in(path);
    uint32_t count = 0;
    return in.one(&count) && in.many(count, trees);
}

bool load_outline(Reader *in, std::vector<dai_vec2> *outline) {
    uint32_t count = 0;
    return in->one(&count) && in->many(count, outline);
}

bool load_sculpture(const std::string &path, Sculpture *s) {
    Reader in(path);
    if (!in.one(&s->extent)) return false;
    for (int i = 0; i < PIECES; ++i)
        if (!load_outline(&in, &s->block[i]) || !load_outline(&in, &s->core[i])) return false;
    return true;
}

} // namespace

bool load(const std::string &folder, Data *out, std::string *error) {
    if (!load_land(folder + "/land.bin", &out->land)) *error = "land.bin";
    else if (!load_trees(folder + "/trees.bin", &out->trees)) *error = "trees.bin";
    else if (!load_sculpture(folder + "/sculpture.bin", &out->sculpture)) *error = "sculpture.bin";
    else return true;
    *error = folder + "/" + *error + " is missing or damaged; tools/lake/prepare.py writes it";
    return false;
}

} // namespace lake
