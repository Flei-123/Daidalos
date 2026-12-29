/* The channels of a face, by the names every tool uses: the 52 of ARKit, then the 15
 * mouths of speech. Meshes, clips, films and `<node>.face.<name>` all speak of these. */
#ifndef DAI_FACE_H
#define DAI_FACE_H

#define DAI_FACE_CHANNELS(X) \
    X(browDownLeft) X(browDownRight) X(browInnerUp) X(browOuterUpLeft) X(browOuterUpRight) \
    X(cheekPuff) X(cheekSquintLeft) X(cheekSquintRight) \
    X(eyeBlinkLeft) X(eyeBlinkRight) X(eyeLookDownLeft) X(eyeLookDownRight) X(eyeLookInLeft) X(eyeLookInRight) \
    X(eyeLookOutLeft) X(eyeLookOutRight) X(eyeLookUpLeft) X(eyeLookUpRight) \
    X(eyeSquintLeft) X(eyeSquintRight) X(eyeWideLeft) X(eyeWideRight) \
    X(jawForward) X(jawLeft) X(jawOpen) X(jawRight) \
    X(mouthClose) X(mouthDimpleLeft) X(mouthDimpleRight) X(mouthFrownLeft) X(mouthFrownRight) X(mouthFunnel) \
    X(mouthLeft) X(mouthLowerDownLeft) X(mouthLowerDownRight) X(mouthPressLeft) X(mouthPressRight) X(mouthPucker) \
    X(mouthRight) X(mouthRollLower) X(mouthRollUpper) X(mouthShrugLower) X(mouthShrugUpper) \
    X(mouthSmileLeft) X(mouthSmileRight) X(mouthStretchLeft) X(mouthStretchRight) \
    X(mouthUpperUpLeft) X(mouthUpperUpRight) X(noseSneerLeft) X(noseSneerRight) X(tongueOut) \
    X(viseme_sil) X(viseme_PP) X(viseme_FF) X(viseme_TH) X(viseme_DD) X(viseme_kk) X(viseme_CH) X(viseme_SS) \
    X(viseme_nn) X(viseme_RR) X(viseme_aa) X(viseme_E) X(viseme_I) X(viseme_O) X(viseme_U)

#define DAI_FACE_NAME(name) DAI_FACE_##name,
enum dai_face_channel { DAI_FACE_CHANNELS(DAI_FACE_NAME) DAI_FACE_CHANNEL_COUNT };
#undef DAI_FACE_NAME

#endif
