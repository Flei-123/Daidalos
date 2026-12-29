// The changes a recipe or a command can ask of a library motion.
#ifndef DAI_MOTION_EDITS_HPP
#define DAI_MOTION_EDITS_HPP

#include "../dai_json.hpp"
#include "store.hpp"

namespace daimotion {

/* Loads by name, then applies "from"/"to" (seconds) and "mirror". */
inline bool load_edited(const daijson::Value &spec, const std::string &name, Motion &out, std::string *err) {
    if (!load_by_name(name, out, err)) return false;
    const daijson::Value *from = spec.get("from"), *to = spec.get("to"), *flip = spec.get("mirror");
    if (from || to) cut(out, from ? from->num() : 0, to ? to->num() : out.duration());
    if (flip && flip->boolean) mirror(out);
    return true;
}

} // namespace daimotion

#endif
