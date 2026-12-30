// What a director of the running game needs: start a take over, write the
// properties scene.set knows, pose skinned models and ask how big a node is.
// Caller: src/film/.
#ifndef DAI_GAME_STAGING_HPP
#define DAI_GAME_STAGING_HPP

#include "game.hpp"

#include <string>
#include <vector>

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
// Both after set_pose, which clears them: the clip it was switched from, and
// another one for the spine and above.
bool fade_from(dai_node node, const std::string &clip, float from_at, float to_at, float since, float length);
bool set_upper(dai_node node, const std::string &clip, float seconds);
// After set_pose: the time given stands, the clip does not follow the way of the node.
void keep_clip_time(dai_node node);
// kit.clip's `speed`: paces a walk only while its node has not travelled.
void keep_clip_pace(dai_node node);
// The m/s a clip has to travel with for its feet not to slide, 0 for one made to stand.
float clip_travel(dai_node node, const std::string &clip);
// The nodes with a pose at this moment, and where the joints of one of them are.
std::vector<dai_node> posed_nodes();
struct JointNow {
    bool there = false;
    dai_vec3 model{};                   // in the space of the figure
    dai_quat turn{ 0, 0, 0, 1 };
    dai_vec3 world{};
};
// `late`: seconds of the moment after the last tick (negative between two).
bool posed_joints(dai_node node, double late, const std::vector<std::string> &joints, std::vector<JointNow> *out);
// Where a joint of the node's model is in the world, in its current pose.
bool joint_position(dai_node node, const std::string &joint, dai_vec3 *out);
// Whether its model has the mouth shapes of speech (docs/PEOPLE.md).
bool can_speak(dai_node node);
// How long that clip is; 0 without one.
float clip_seconds(dai_node node, const std::string &clip);
void clear_poses();
void clear_pose(dai_node node);

// What lies between two ticks (between/README.md). keep_tick() remembers how the world
// looks at this one; from the second on, render_frame(alpha) draws what is between the
// last two, 1 = as at the later. Holds until the next take.
void keep_tick();
void forget_ticks();
// The nodes whose places shown_transform() is asked for, from the next keep_tick() on.
void watch(const std::vector<dai_node> &nodes);
// The moment shown_transform() answers for.
void show_between(float alpha);
bool shown_transform(dai_node node, dai_vec3 *position, dai_quat *rotation);
// How much of its way since the last frame everything is smeared along, 0..1
// (dai_render_motion). Below 0 = as much as the effect motion_blur says.
void open_shutter(float share);
// Stands for a render_frame() that is not drawn: the way of the next frame begins here.
void pass_over(const Camera &camera, float alpha);
// The film grain and the noise of the next frames come from this number instead of the tick,
// of which slow motion shows several pictures. -1 = from the tick again.
void seed_grain(long number);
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
// The box around what a node shows, a posed model in its pose. false for one that shows nothing.
bool node_box(dai_node node, NodeBox *out);
// The room it takes: this box, or one for every joint of a skinned model. Empty for one that shows nothing.
std::vector<NodeBox> node_boxes(dai_node node);

}  // namespace daigame

#endif
