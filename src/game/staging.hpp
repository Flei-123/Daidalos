// What a director of the running game needs: start a take over, write the
// properties scene.set knows, pose skinned models and ask how big a node is.
// Caller: src/film/.
#ifndef DAI_GAME_STAGING_HPP
#define DAI_GAME_STAGING_HPP

#include "game.hpp"

#include <string>

namespace daigame {

// Loads `scene` (VFS path, "" = the current one) from its file again, at tick 0
// with an empty history. The renderer and its models stay.
bool restart_take(const std::string &scene, std::string *error);

enum class PropertyKind { NONE, NUMBER, VECTOR, WORD };

// Paths as in node.setNum/setVec/setStr, "transform.position/rotation" included.
PropertyKind read_property(dai_node node, const std::string &path, float out[3], std::string *word);
// Writes it into the running game; nothing is saved. Call show_changes() after
// the last one of a moment.
void write_property(dai_node node, const std::string &path, const float value[3]);
void write_property_word(dai_node node, const std::string &path, const std::string &word);
// Turns the node's front (-z, where lamps and cameras look) towards a point.
void aim_node(dai_node node, const float point[3]);
void show_changes();
// The .daimat materials of the scene now, not only with the next frame.
void paint_materials();

// Poses a node's skinned model at a time of one of its clips until
// clear_poses(). false: the node has no model with a clip of that name.
bool set_pose(dai_node node, const std::string &clip, float seconds);
// Where a joint of the node's model is in the world, in its current pose.
bool joint_position(dai_node node, const std::string &joint, dai_vec3 *out);
// How long that clip is; 0 without one.
float clip_seconds(dai_node node, const std::string &clip);
void clear_poses();

// How many seconds after its last tick the game is shown, for what runs on
// between two ticks (water). Holds until the next call or take.
void set_moment(double seconds);
// Off: nothing lets go of particles, and a run costs a fraction. Answers what it was.
bool switch_particles(bool on);
// Where the film looks from; swarms with the target "camera" come there.
void set_viewer(dai_vec3 eye);

// The ground and the water surface at a place of the world. false: none there.
bool ground_height(float x, float z, float *y);
bool water_height(float x, float z, float *y);

struct NodeBox {
    dai_vec3 centre{};
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_vec3 half{};
};
// The box around what a node shows. false for one that shows nothing.
bool node_box(dai_node node, NodeBox *out);

}  // namespace daigame

#endif
