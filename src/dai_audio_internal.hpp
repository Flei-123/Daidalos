// The backend struct, shared by the dai_audio*.cpp files. Only they know Aulos.
#ifndef DAI_AUDIO_INTERNAL_HPP
#define DAI_AUDIO_INTERNAL_HPP

#include "dai_audio.h"

#ifndef DAI_NO_AUDIO
extern "C" {
#include "aulos.h"
}
#endif

struct dai_audio_backend {
#ifndef DAI_NO_AUDIO
    aul_system *sys = nullptr;
#endif
    dai_audio_mixer_fn mixer_fn = nullptr;  /* bound mixer source, may be null */
    const void *mixer_user = nullptr;
};

#endif
