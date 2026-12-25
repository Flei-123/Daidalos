#include "model_material.hpp"

#include "answer.hpp"

#include "../dai_png.hpp"
#include "../gputex/picture.hpp"

#include <map>

namespace daiasset {

namespace {

using daijson::Value;
using gputex::Picture;

const double DEFAULT_CUTOFF = 0.5;       /* what glTF says when the file does not */

class Reader {
public:
    Reader(const Value &gltf, const ModelFiles &files, ImportedModel *out) : gltf_(gltf), files_(files), out_(*out) {}

    bool read(const Value &from, daigltf::Material *m, std::string *why) {
        static const Value nothing;
        const Value *pbr = from.get("pbrMetallicRoughness");
        if (!pbr) pbr = &nothing;
        m->name = from.str_at("name");
        m->metallic = (float)pbr->num_at("metallicFactor", 1);
        m->roughness = (float)pbr->num_at("roughnessFactor", 1);
        read_rgb(pbr->get("baseColorFactor"), m->base_color);
        read_rgb(from.get("emissiveFactor"), m->emissive);
        const std::string color = uri(*pbr, "baseColorTexture"), orm = uri(*pbr, "metallicRoughnessTexture");
        /* Files of this library call the packed map "arm"; a plain roughness
         * picture in its place is grey and says nothing about occlusion. */
        m->orm_has_occlusion = !uri(from, "occlusionTexture").empty() || orm.find("_arm_") != std::string::npos;
        return add_color(from, color, m, why) && add(orm, &m->orm_image, why) &&
               add(uri(from, "normalTexture"), &m->normal_image, why) &&
               add(uri(from, "emissiveTexture"), &m->emissive_image, why);
    }

private:
    static void read_rgb(const Value *v, float *rgb) {
        for (size_t i = 0; v && i < 3 && v->size() >= 3; ++i) rgb[i] = (float)v->at(i)->num(rgb[i]);
    }

    /* The file a texture slot shows, or "". */
    std::string uri(const Value &owner, const char *slot) const {
        const Value *texture = owner.get(slot), *textures = gltf_.get("textures"), *images = gltf_.get("images");
        const Value *t = texture && textures ? textures->at((size_t)texture->int_at("index", -1)) : nullptr;
        const Value *image = t && images ? images->at((size_t)t->int_at("source", -1)) : nullptr;
        return image ? image->str_at("uri") : "";
    }

    bool decode(const Bytes &file, const std::string &name, Picture *picture, std::string *why) const {
        std::string error;
        return (gputex::read_picture(file.data(), file.size(), picture, &error) && error.empty()) ||
               fail(why, name + " is not a usable picture: " + error);
    }

    bool add(const std::string &name, int *index, std::string *why) {
        if (name.empty()) return true;
        const auto known = index_of_.find(name);
        if (known != index_of_.end()) { *index = known->second; return true; }
        const auto file = files_.files.find(name);
        if (file == files_.files.end()) return fail(why, "the glTF names a picture that did not come along: " + name);
        Picture picture;
        if (!decode(file->second, name, &picture, why)) return false;
        *index = index_of_[name] = keep(file->second);
        return true;
    }

    /* Blended leaves are cut out as well: the engine blends glass only. Some
     * files forget to say that their picture has holes, the opacity tells. */
    bool add_color(const Value &from, const std::string &name, daigltf::Material *m, std::string *why) {
        const auto opacity = files_.opacity.find(name);
        if (opacity == files_.opacity.end()) {
            if (std::string(from.str_at("alphaMode", "OPAQUE")) != "OPAQUE")
                out_.warnings.push_back(m->name + " should be cut out, but the source has no opacity picture for it");
            return add(name, &m->base_image, why);
        }
        m->alpha_cutoff = (float)from.num_at("alphaCutoff", DEFAULT_CUTOFF);
        const auto known = index_of_.find(name);
        if (known != index_of_.end()) { m->base_image = known->second; return true; }
        Picture color, holes;
        const auto file = files_.files.find(name);
        if (file == files_.files.end()) return fail(why, "the glTF names a picture that did not come along: " + name);
        if (!decode(file->second, name, &color, why) || !decode(opacity->second, name + " (opacity)", &holes, why)) return false;
        for (uint32_t y = 0; y < color.h; ++y)
            for (uint32_t x = 0; x < color.w; ++x) {
                const size_t hole = (size_t)(y * (uint64_t)holes.h / color.h) * holes.w + (size_t)(x * (uint64_t)holes.w / color.w);
                color.rgba[((size_t)y * color.w + x) * 4 + 3] = holes.rgba[hole * 4];
            }
        m->base_image = index_of_[name] = keep(daiimg::encode_png_rgba(color.rgba.data(), color.w, color.h));
        return true;
    }

    int keep(Bytes picture) {
        out_.pictures.push_back(std::move(picture));
        return (int)out_.pictures.size() - 1;
    }

    const Value &gltf_;
    const ModelFiles &files_;
    ImportedModel &out_;
    std::map<std::string, int> index_of_;
};

} // namespace

bool read_model_materials(const Value &gltf, const ModelFiles &files, ImportedModel *out, std::string *why) {
    Reader reader(gltf, files, out);
    const Value *list = gltf.get("materials");
    for (size_t i = 0; list && i < list->size(); ++i) {
        daigltf::Material m;
        if (!reader.read(*list->at(i), &m, why)) return false;
        out->materials.push_back(m);
    }
    return true;
}

} // namespace daiasset
