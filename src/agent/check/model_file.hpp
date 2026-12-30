// The triangles of a .glb on the CPU, placed by its node tree, with what the
// checks need to know about them. No renderer.
#ifndef DAI_AGENT_CHECK_MODEL_FILE_HPP
#define DAI_AGENT_CHECK_MODEL_FILE_HPP

#include "../../modelling/mesh.hpp"

#include <map>
#include <string>
#include <vector>

namespace daicheck {

using daimodel::TriMesh;
using daimodel::V3;

struct ModelPart {
    std::string material;
    // Model space; a skinned part stays in mesh space, joint matrices place it.
    TriMesh mesh;
    // Per vertex, only for skinned parts: joints number through all skins.
    std::vector<int> joints;          // four per vertex
    std::vector<float> weights;       // four per vertex
};

struct ModelFile {
    std::vector<ModelPart> parts;
    std::vector<std::string> joint_names;
};

// `path` may end in "#name", which keeps the nodes or materials of that name.
// Coarse levels of detail are left out. False when the file cannot be read.
bool read_model(const std::string &path, ModelFile *out);

}  // namespace daicheck

#endif
