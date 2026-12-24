// A scene document opened from disk, edited and written back. Edits always go
// to the file, so one-shot CLI calls and a long `serve` session agree.
#ifndef DAI_AGENT_SCENE_FILE_HPP
#define DAI_AGENT_SCENE_FILE_HPP

#include "session.hpp"

#include "dai_doc.h"

#include <string>
#include <vector>

namespace daiagent {

class SceneFile {
public:
    SceneFile() = default;
    SceneFile(const SceneFile &) = delete;
    SceneFile &operator=(const SceneFile &) = delete;
    ~SceneFile() { if (doc_) dai_doc_destroy(doc_); }

    // Resolves project/scene from the arguments and loads it.
    Result open(const Args &args);
    // An empty scene; one that exists is left alone.
    Result create(const Args &args);
    // Writes the document and stops a running session, which would be stale.
    Result save();

    dai_doc *doc() const { return doc_; }
    const SceneRef &ref() const { return ref_; }
    std::vector<dai_node> nodes() const;
    // A node by id (number) or by unique name (string).
    Result find(const daijson::Value *key, dai_node *out) const;

private:
    dai_doc *doc_ = nullptr;
    SceneRef ref_;
};

// Short by default; `detail` adds rotation, colour, light and collider fields.
Json node_json(const dai_doc *doc, dai_node node, bool detail);

// Sets a component property by the path behaviours use ("light.intensity").
Result set_property(dai_doc *doc, dai_node node, const std::string &path,
                    const daijson::Value *value);

}  // namespace daiagent

#endif
