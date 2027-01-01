// One sentence, English or German, as the sliders and things of the key "human".
#ifndef DAI_HUMAN_DESCRIBE_HPP
#define DAI_HUMAN_DESCRIBE_HPP

#include <string>
#include <vector>

namespace daihuman {

struct Description {
    std::string              human;        /* the object, as JSON */
    std::vector<std::string> ignored;      /* words that changed nothing */
};

/* The same sentence gives the same person; what it leaves open follows from its words. */
Description describe(const std::string &sentence);

} // namespace daihuman

#endif
