// The archives and the body data one build needs, each opened once.
#ifndef DAI_HUMAN_LIBRARY_HPP
#define DAI_HUMAN_LIBRARY_HPP

#include "archive.hpp"
#include "pack.hpp"

#include <memory>

namespace daihuman {

class Library {
public:
    explicit Library(daiasset::Fetch fetch) : fetch_(std::move(fetch)) {}

    /* Null when it is neither here nor on the net. */
    const Archive *archive(const std::string &name, std::string *why);
    /* From the binary file in the cache, or made anew and put there. */
    const Pack *pack(std::string *why);

    /* Names of everything a build took from, for the licences. */
    std::vector<std::string> used() const { return used_; }

private:
    void note(const std::string &name);

    daiasset::Fetch fetch_;
    std::map<std::string, std::unique_ptr<Archive>> open_;
    std::unique_ptr<Pack> pack_;
    std::vector<std::string> used_;
};

} // namespace daihuman

#endif
