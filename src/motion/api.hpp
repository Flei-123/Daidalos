// What the commands do with motions: put them on a .glb, take them in.
#ifndef DAI_MOTION_API_HPP
#define DAI_MOTION_API_HPP

#include "check.hpp"
#include "retarget.hpp"
#include "store.hpp"

#include "../dai_json.hpp"

namespace daimotion {

struct Applied {
    std::string clip, motion;
    double      duration = 0, speed_x = 0, speed_z = 0;
    bool        loop = false;
    Quality     quality;
    std::vector<V3> path;   /* see Retargeted */
};

/* `clips` is an array of motion names or {"name", "motion", "mirror", "from", "to"}.
 * `model` and `out` may be the same file. */
bool apply_to_glb(const std::string &model, const daijson::Value &clips, const std::string &out,
                  std::vector<Applied> &report, std::string *err);

struct Import {
    std::string clip;       /* one animation of a .glb, empty = all */
    Entry       entry;      /* name (empty: the file's), words, source, licence */
    Loop        loop = Loop::AUTO;
    double      from = 0, to = 0;   /* seconds, both 0 = everything */
    bool        search_loop = false;   /* cut to the most seamless window */
    std::string folder;     /* library to write to, empty = the user's */
};

struct Imported {
    std::string name;
    Check       check;
};

bool import_file(const std::string &path, const Import &how, std::vector<Imported> &done, std::string *err);

} // namespace daimotion

#endif
