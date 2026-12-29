#include "expressions.hpp"

namespace daiface {
namespace {

#define DAI_TEXT(name) #name,
const char *const NAMES[] = { DAI_FACE_CHANNELS(DAI_TEXT) };
#undef DAI_TEXT

// A channel that exists twice is named without its side and moves both.
struct Pull { const char *channel; float amount; };
struct Expression { const char *name; std::vector<Pull> pulls; };

const std::vector<Expression> &expressions() {
    static const std::vector<Expression> all = {
        // Full corners alone are a smirk: the cheeks come up and forward and show the upper teeth.
        { "happy", { { "mouthSmile", 0.9f }, { "cheekSquint", 0.9f }, { "cheekPuff", 0.1f }, { "eyeSquint", 0.35f }, { "mouthUpperUp", 0.45f },
                     { "mouthLowerDown", 0.25f }, { "mouthStretch", 0.2f }, { "jawOpen", 0.06f }, { "browInnerUp", 0.3f }, { "browOuterUp", 0.2f } } },
        { "sad", { { "browInnerUp", 1.0f }, { "mouthFrown", 0.95f }, { "mouthShrugLower", 0.6f }, { "eyeSquint", 0.25f },
                   { "eyeBlink", 0.22f }, { "eyeLookDown", 0.3f } } },
        { "angry", { { "browDown", 1.0f }, { "noseSneer", 0.4f }, { "eyeWide", 0.35f }, { "mouthPress", 0.9f }, { "mouthRollLower", 0.3f },
                     { "mouthFrown", 0.55f }, { "jawForward", 0.5f } } },
        { "afraid", { { "browInnerUp", 1.0f }, { "browOuterUp", 0.4f }, { "eyeWide", 1.0f }, { "mouthStretch", 1.0f }, { "mouthLowerDown", 0.4f },
                      { "jawOpen", 0.25f } } },
        { "disgusted", { { "noseSneer", 1.0f }, { "browDown", 0.45f }, { "mouthUpperUp", 1.0f }, { "mouthFrown", 0.6f }, { "eyeSquint", 0.8f },
                         { "cheekSquint", 0.6f }, { "mouthShrugLower", 0.5f } } },
        { "surprised", { { "browInnerUp", 1.0f }, { "browOuterUp", 1.0f }, { "eyeWide", 1.0f }, { "jawOpen", 0.55f }, { "mouthFunnel", 0.3f } } },
        { "pain", { { "browDown", 0.9f }, { "browInnerUp", 0.6f }, { "eyeSquint", 1.0f }, { "eyeBlink", 0.45f }, { "noseSneer", 0.8f },
                    { "mouthStretch", 0.9f }, { "mouthUpperUp", 0.5f }, { "mouthLowerDown", 0.4f }, { "cheekSquint", 0.8f }, { "jawOpen", 0.12f } } },
        { "tired", { { "eyeBlink", 0.42f }, { "browInnerUp", 0.35f }, { "mouthFrown", 0.35f }, { "eyeLookDown", 0.25f }, { "jawOpen", 0.06f } } },
    };
    return all;
}

void pull(const Pull &p, float amount, Channels *out) {
    const std::string name = p.channel;
    for (const std::string &one : { name, name + "Left", name + "Right" }) {
        const int channel = channel_named(one);
        if (channel >= 0) (*out)[(size_t)channel] += p.amount * amount;
    }
}

}  // namespace

const char *channel_name(size_t index) { return index < DAI_FACE_CHANNEL_COUNT ? NAMES[index] : ""; }

int channel_named(const std::string &name) {
    for (int i = 0; i < DAI_FACE_CHANNEL_COUNT; ++i) if (name == NAMES[i]) return i;
    return -1;
}

std::vector<std::string> expression_names() {
    std::vector<std::string> out;
    for (const Expression &e : expressions()) out.push_back(e.name);
    return out;
}

bool add_expression(const std::string &name, float amount, Channels *out) {
    for (const Expression &e : expressions()) {
        if (name != e.name) continue;
        for (const Pull &p : e.pulls) pull(p, amount, out);
        return true;
    }
    return false;
}

}  // namespace daiface
