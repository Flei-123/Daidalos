// The chunks of a .glb and the growing of its accessors, for code that edits a
// file and leaves the rest as it was.
#ifndef DAI_MOTION_GLB_FILE_HPP
#define DAI_MOTION_GLB_FILE_HPP

#include "../dai_json.hpp"
#include "../dai_json_write.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daimotion {
namespace glbfile {

struct File {
    std::vector<uint8_t> bytes, bin;
    daijson::Document    doc;
};

bool open(const std::string &path, File &f);
bool write(const std::string &path, const std::string &json, const std::vector<uint8_t> &bin);

/* The accessors and views of the file, growing by the new ones. */
struct Growing {
    std::vector<uint8_t> &bin;
    daijson::Json accessors = daijson::Json::array(), views = daijson::Json::array();
    int accessor_count = 0, view_count = 0;

    explicit Growing(std::vector<uint8_t> &b) : bin(b) {}
    /* Starts with the views and accessors the file already has. */
    void keep(const daijson::Value &root);
    /* One accessor over `size` bytes; the caller adds what glTF wants on top. */
    int add_raw(const void *data, size_t size, size_t count, int component_type, const char *type,
                daijson::Json extra = daijson::Json::object());
    int add(const std::vector<float> &values, int width);
};

} // namespace glbfile
} // namespace daimotion

#endif
