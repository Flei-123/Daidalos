// Parts of a world: scene files that are attached under an anchor node while the
// game runs (docs/STREAMING.md).
#ifndef DAI_GAME_PARTS_HPP
#define DAI_GAME_PARTS_HPP

#include "dai_doc.h"
#include "light/baked_light.hpp"

#include <future>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace daigame {

// What a part looked like when it was left, kept for the rest of the run.
struct PartMemory {
    std::map<dai_node, dai_node_desc> changed;
    std::set<dai_node> removed;
};

struct DocFree { void operator()(dai_doc *d) const { dai_doc_destroy(d); } };

// What the worker hands over.
struct PartSource {
    std::unique_ptr<dai_doc, DocFree> doc;      // null: `error` says why
    std::shared_ptr<const dailight::BakedLight> light;  // a merge may outlive the part
    std::string error;
};

enum class PartStage { UNLOADED, READING, ATTACHING, READY, FAILED };

struct Part {
    dai_node anchor = DAI_INVALID_NODE;
    std::string name, file;
    float reach = 0;
    dai_node first_id = 0;              // its nodes are numbered from here, the same on every load
    PartStage stage = PartStage::UNLOADED;
    int asked = -1;                     // by a behaviour: 1 keep, 0 drop, -1 by distance
    uint64_t attach_at = 0;             // the tick; fixed when asked, so a replay agrees
    std::future<PartSource> job;
    PartSource source;
    std::vector<dai_node> order;        // of the source, the order it is attached in
    size_t next = 0;
    std::map<dai_node, dai_node_desc> pristine;     // by id in the world, as the file has it
    std::vector<uint32_t> sounds;       // autoplay voices to stop with it
};

struct PartsRun {
    std::vector<Part> list;
    std::map<std::string, PartMemory> memory;       // by part name
    int late = 0;                       // times a tick had to wait for the worker
};

void start_parts();                     // after a scene is loaded: finds anchors, loads what is near
void update_parts();                    // once per tick
void release_parts();                   // the run ends
Part *part_named(const std::string &name);
void prewarm_part_assets();             // once per picture: one model of a part on its way
void preload_part_looks();              // behind the loading picture: what any part will draw with

// part_read.cpp: runs on a worker, touches no game state.
std::future<PartSource> read_part(const std::string &file);
// part_nodes.cpp
void attach_batch(Part *part, size_t most);
void capture_memory(const Part &part);
void remove_part_nodes(const Part &part);

}  // namespace daigame
#endif
