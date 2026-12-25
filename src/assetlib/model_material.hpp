// The materials of a downloaded glTF, with their pictures checked.
#ifndef DAI_ASSETLIB_MODEL_MATERIAL_HPP
#define DAI_ASSETLIB_MODEL_MATERIAL_HPP

#include "model_read.hpp"

#include "../dai_json.hpp"

namespace daiasset {

bool read_model_materials(const daijson::Value &gltf, const ModelFiles &files, ImportedModel *out, std::string *why);

} // namespace daiasset

#endif
