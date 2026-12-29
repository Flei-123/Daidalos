// A .glb as a node tree with animations: what motions are read from and put into.
#ifndef DAI_MOTION_GLB_HPP
#define DAI_MOTION_GLB_HPP

#include "source.hpp"

#include <memory>

namespace daimotion {

class Glb {
public:
    Glb();
    ~Glb();
    bool open(const std::string &path, std::string *err);

    /* The skin's joints and what they hang from; every node when there is no skin.
     * `gltf_node` receives the file's node index of each rig node. */
    void tree(Rig &out, std::vector<int> *gltf_node) const;
    /* tree() of a biped: fails when a required joint is missing. */
    bool rig(Rig &out, std::vector<int> *gltf_node, std::string *err) const;
    std::vector<std::string> animation_names() const;
    bool sample(size_t animation, const Rig &rig, const std::vector<int> &gltf_node, std::vector<Pose> &out,
                std::string *err) const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace daimotion

#endif
