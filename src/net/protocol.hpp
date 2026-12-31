// What goes over the line. decode() is the only door for bytes from the
// network: a message it returns has checked sizes and finite, bounded numbers.
#ifndef DAI_NET_PROTOCOL_HPP
#define DAI_NET_PROTOCOL_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dainet {

const uint8_t PROTOCOL_VERSION = 1;
const int MAX_PLAYERS = 4;
const size_t CODE_LENGTH = 6;
const size_t MAX_THINGS = 32;       // what still fits one snapshot datagram
const float MAX_COORDINATE = 100000.0f;

struct Pose {
    float pos[3] = { 0, 0, 0 };
    float rot[4] = { 0, 0, 0, 1 };      // x y z w
};

enum class Type : uint8_t {
    JOIN = 1,       // guest: may I, with this code
    WELCOME,        // host: yes, this is your slot and token
    REFUSE,         // host: no
    MOVE,           // guest: where my player is
    SNAPSHOT,       // host: where players and things are
    EVENT,          // either: one reliable event
    ACK,            // either: events up to here arrived
    LEAVE,          // either: gone
};

enum class Refusal : uint8_t { VERSION = 1, FULL };

enum class EventKind : uint8_t {
    USE = 1,        // guest: I used thing `id`
    VALUE,          // host: value `id` is `value`
    CORRECT,        // host: your move was refused, stand at `pose`; `id` numbers it
};

struct Event {
    EventKind kind = EventKind::USE;
    uint32_t id = 0;
    double value = 0;
    Pose pose;
};

struct Entity {
    uint32_t id = 0;        // slot of a player, hash of a thing
    bool player = false;
    Pose pose;
};

// One struct for every type; a type uses the fields that concern it.
struct Message {
    Type type = Type::LEAVE;
    uint32_t token = 0;             // all but JOIN and REFUSE
    std::string code;               // JOIN
    uint8_t version = PROTOCOL_VERSION;     // JOIN
    uint8_t slot = 0;               // WELCOME
    uint8_t players = 0;            // SNAPSHOT: bit per slot
    Refusal refusal = Refusal::FULL;
    uint32_t seq = 0;               // MOVE order, EVENT number, ACK: all up to it
    uint32_t correction = 0;        // MOVE: the last correction the guest obeyed
    double time = 0;                // MOVE, SNAPSHOT: clock of the sender
    Pose pose;                      // MOVE
    std::vector<Entity> entities;   // SNAPSHOT
    Event event;                    // EVENT
};

std::vector<uint8_t> encode(const Message &message);
bool decode(const std::vector<uint8_t> &bytes, Message *out);

// The same on every machine: names are how two processes speak of one node.
uint32_t name_id(const std::string &name);

}  // namespace dainet

#endif
