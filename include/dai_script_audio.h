/* Sound from a behaviour, as the global `audio`. Included by dai_script.h.
 * Names are EVENT names of the Aulos bank, not files: what a sound is made of
 * belongs in the bank.
 *
 *   audio.play(name[, volume, pitch])            -> handle (0 = nothing played)
 *   audio.play(name, {volume, pitch, bus, follow: node, at: [x,y,z],
 *                     switch: {surface: "snow"}})
 *   audio.play3d(name, x, y, z[, volume, pitch]) -> or the same object after z
 *   audio.stop(h)  audio.playing(h)
 *   audio.volume(h, v)  audio.pitch(h, v)  audio.param(h, name, value)
 *   audio.move(h, x, y, z)  audio.follow(h, node)
 *   audio.setSwitch(group, value)
 *   audio.state(name, on[, fadeSeconds])         -> a "states" mix of the bank
 *   audio.bus(name, {volume, mute, effects: [...]})
 *   audio.send(from, to, level)  audio.busParam(bus, effect, param, value)
 *   audio.listener(x, y, z, fwdX, fwdY, fwdZ)    -> default: the camera
 *   audio.music(name[, intensity])  audio.intensity(x)
 *   audio.stinger(name)  audio.musicStop([fadeSeconds])
 *
 * A host that binds nothing leaves `audio` undefined; a missing sound must
 * never stop a game. A misspelled option is a script error. */
#ifndef DAI_SCRIPT_AUDIO_H
#define DAI_SCRIPT_AUDIO_H

typedef struct dai_script_sound {
    const double *pos;          /* NULL: 2D                              */
    double        volume, pitch;
    const char   *bus;          /* NULL: the event's own                 */
    const char   *switch_group, *switch_value;
    double        follow;       /* node the sound stays on, < 0: none    */
} dai_script_sound;

enum { DAI_SOUND_VOLUME = 0, DAI_SOUND_PITCH = 1 };

/* Every entry point is optional. */
typedef struct dai_script_audio_host {
    double (*play)(const char *event, const dai_script_sound *sound, void *user);
    void   (*stop)(double handle, void *user);
    void   (*listener)(const double *pos, const double *fwd, void *user);
    void  *user;
    /* adaptive music; intensity is 0..1, changes land on the next bar line */
    double (*music)(const char *name, double intensity, void *user); /* 0 = unknown */
    void   (*intensity)(double value, void *user);
    double (*stinger)(const char *name, void *user);                 /* 0 = unknown */
    void   (*music_stop)(double fade_seconds, void *user);
    /* running sounds */
    int    (*playing)(double handle, void *user);
    void   (*set)(double handle, int what, double value, void *user);
    int    (*param)(double handle, const char *name, double value, void *user);
    void   (*move)(double handle, const double *pos, void *user);
    void   (*follow)(double handle, double node, void *user);
    /* the mix */
    void   (*set_switch)(const char *group, const char *value, void *user);
    int    (*state)(const char *name, int on, double fade_seconds, void *user);
    /* volume NaN, mute < 0, effects NULL: leave that alone */
    int    (*bus)(const char *name, double volume, int mute, const char *effects_json, void *user);
    int    (*send)(const char *from, const char *to, double level, void *user);
    int    (*bus_param)(const char *bus, int effect, const char *param, double value, void *user);
} dai_script_audio_host;

#endif /* DAI_SCRIPT_AUDIO_H */
