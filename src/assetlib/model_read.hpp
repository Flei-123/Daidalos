// A downloaded glTF as triangles and materials: transforms applied, cut out
// pictures put together, a collection taken apart into its pieces.
#ifndef DAI_ASSETLIB_MODEL_READ_HPP
#define DAI_ASSETLIB_MODEL_READ_HPP

#include "source.hpp"

#include "../dai_gltf_scene.hpp"
#include "../modelling/mesh.hpp"

namespace daiasset {

struct ModelSurface {
    int material = -1;                     /* of ImportedModel::materials, -1 = none */
    daimodel::TriMesh mesh;
};

struct ModelObject {
    std::string variant;                   /* "" when the asset is one single thing */
    std::vector<ModelSurface> surfaces;    /* one per material */
};

struct ImportedModel {
    std::vector<Bytes> pictures;           /* what the image numbers of the materials count */
    std::vector<daigltf::Material> materials;
    std::vector<ModelObject> objects;
    std::vector<std::string> warnings;
};

bool read_model(const ModelFiles &files, ImportedModel *out, std::string *why);

} // namespace daiasset

#endif
