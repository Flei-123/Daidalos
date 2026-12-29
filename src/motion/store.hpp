// Motions on disk: one small .dmc per motion and an index that describes them.
#ifndef DAI_MOTION_STORE_HPP
#define DAI_MOTION_STORE_HPP

#include "motion.hpp"

namespace daimotion {

struct Entry {
    std::string name, words_en, words_de, source, license, text;   /* words: space separated */
    double      duration = 0, speed = 0;   /* speed in hip heights per second */
    bool        loop = false;
    std::string folder;                    /* the library it lives in */
};

bool save_motion(const std::string &path, const Motion &m, std::string *err);
bool load_motion(const std::string &path, Motion &out, std::string *err);

/* The shipped library ($DAI_MOTION_DIR, else assets/motion above the program or
 * the working folder) and the user's own imports, which win on equal names. */
std::vector<Entry> library();
bool load_by_name(const std::string &name, Motion &out, std::string *err);
std::string user_library();

/* Writes the motion into a library folder and adds or replaces its entry. */
bool add_to_library(const std::string &folder, const Motion &m, Entry entry, std::string *err);

} // namespace daimotion

#endif
