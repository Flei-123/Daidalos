// The film file without a renderer: times, statements, curves, pulses, and what
// fades do to a picture.
//
//   ./build/test_film

#include "blink.hpp"
#include "curve.hpp"
#include "parse.hpp"
#include "pixels.hpp"
#include "screens.hpp"
#include "time_value.hpp"
#include "video_time.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace daifilm;

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

const char *const SAMPLE = R"(
# a comment
size 640x360
fps 24
tempo 120 4
scene scenes/a.daidalos
effects quality=high
blur samples=4 shutter=0.5
mark hit 1beat 3beat
music music/cue.mp3 volume=0.5 fade_out=1

shot one 0 2bar fade_in=0.5
  cam.eye 0,1,5 0,1,3
  cam.target @Box+0,0.5,0
  cam.fov 0:30 50%:40 end:20 ease=linear
  Box.transform.rotation 0:0,0,0 2:0,90,0
  pulse Lamp.light.intensity 10 on hit decay=0.5
  sound boom on hit volume=0.7
  say 0.5 1.5 size=0.1 Hello = world # not a comment

shot two 2bar +2 speed=0.25
  env.exposure 1
global
  fx.vignette 0 0.4
)";

void test_times() {
    Clock clock{ 120, 4, 8.0 };
    double t = 0;
    std::string why;
    CHECK(parse_time("2.5", clock, &t, &why) && near(t, 2.5), "seconds");
    CHECK(parse_time("3beat", clock, &t, &why) && near(t, 1.5), "beats %g", t);
    CHECK(parse_time("1bar+1beat", clock, &t, &why) && near(t, 2.5), "bar plus beat %g", t);
    CHECK(parse_time("end-0.5", clock, &t, &why) && near(t, 7.5), "end %g", t);
    CHECK(parse_time("25%", clock, &t, &why) && near(t, 2.0), "percent %g", t);
    CHECK(!parse_time("2x", clock, &t, &why), "unknown unit");
    CHECK(!parse_time("2bar", Clock{}, &t, &why) && why.find("tempo") != std::string::npos, "bar needs tempo");
}

void test_parse() {
    Film film;
    std::string error;
    CHECK(parse_film(SAMPLE, &film, &error), "sample parses: %s", error.c_str());
    CHECK(film.width == 640 && film.height == 360 && film.fps == 24 && film.samples == 4, "settings");
    CHECK(film.shots.size() == 2 && near(film.shots[0].end, 4) && near(film.shots[1].end, 6), "shot times");
    if (film.shots.size() != 2) return;
    CHECK(film.shots[0].scene == "scenes/a.daidalos" && near(film.shots[1].speed, 0.25), "scene and speed");
    CHECK(film.shots[0].tracks.size() == 4 && film.tracks.size() == 1 && film.shots[1].tracks.size() == 1, "tracks");
    CHECK(film.shots[0].tracks[0].keys.size() == 2 && near(film.shots[0].tracks[0].keys[1].time, 4),
          "two values span the shot");
    CHECK(film.shots[0].tracks[1].keys[0].value.follows_node && film.shots[0].tracks[1].keys[0].value.word == "Box",
          "a node as target");
    CHECK(film.shots[0].pulses.size() == 1 && film.shots[0].pulses[0].times.size() == 2, "pulse on a mark");
    CHECK(film.sounds.size() == 2 && near(film.sounds[0].time, 0.5) && near(film.sounds[1].time, 1.5),
          "sounds in film time");
    CHECK(film.titles.size() == 1 && film.titles[0].rows.size() == 1 &&
              film.titles[0].rows[0] == "Hello = world # not a comment",
          "title text as typed: '%s'", film.titles.empty() ? "" : film.titles[0].rows[0].c_str());
    CHECK(near(film.tracks[0].keys[1].time, 6), "a global track spans the film");
}

void expect_error(const char *text, const char *part) {
    Film film;
    std::string error;
    CHECK(!parse_film(text, &film, &error) && error.find(part) != std::string::npos, "expected '%s', got '%s'", part,
          error.c_str());
}

/* What the examples show off has to be written the way this reads it. */
void test_examples() {
    for (const char *path : { "examples/lake/lake.film", "examples/valley/valley.film" }) {
        std::ifstream file(path);
        const std::string text{ std::istreambuf_iterator<char>(file), {} };
        Film film;
        std::string error;
        CHECK(parse_film(text, &film, &error), "%s: %s", path, error.c_str());
    }
}

void test_errors() {
    expect_error("scene a\n", "at least one");
    expect_error("shot a 0 2\n", "no scene");
    expect_error("scene s\nshot a 0 2\nshot b 3 4\n", "line 3");
    expect_error("scene s\nshot a 0 2\n cam.fov 1 2\n cam.fov 3\n", "already has a track");
    expect_error("scene s\nshot a 0 2\n cam.fov 1:30 1:40\n", "go up");
    expect_error("scene s\nshot a 0 2\n zoom 3\n", "unknown statement");
    expect_error("scene s\nshot a 0 2 colour=red\n", "shot options");
    expect_error("scene s\nshot a 0 1.01\nshot b 1.01 1.02\n", "at least one picture");
}

void test_titles() {
    Film film;
    std::string error;
    CHECK(parse_film("scene s\nstyle default font=f/a.ttf shadow=0.3\nstyle big size=0.2 align=left enter=rise,blur\n"
                     "shot a 0 2\nshot b 2 6\n"
                     "  say 1 end style=big pace=0.1 x=0.1 y=0.5;0.4 color=1,0,0 Two\\nrows here\n"
                     "  say 0 1 size=0:0.1;50%:0.2 x<=1 is text\n", &film, &error), "%s", error.c_str());
    if (film.titles.size() != 2) return;
    const Title &t = film.titles[0];
    CHECK(near(t.start, 3) && near(t.end, 6) && t.rows.size() == 2 && t.rows[1] == "rows here", "rows and times");
    CHECK(t.style.font == "f/a.ttf" && near(t.style.shadow, 0.3) && t.style.align == Align::LEFT &&
              t.style.enter.rise && t.style.enter.blur && near(t.style.pace, 0.1), "default, style, own options");
    CHECK(t.style.y.keys.size() == 2 && near(t.style.y.keys[1].time, 3), "two keys span the title");
    CHECK(film.titles[1].style.size.keys.size() == 2 && near(film.titles[1].style.size.keys[1].time, 0.5),
          "timed keys count in the title");
    CHECK(film.titles[1].rows[0] == "x<=1 is text", "no option: '%s'", film.titles[1].rows[0].c_str());
}

void test_speeches() {
    Film film;
    std::string error;
    CHECK(parse_film("scene s\nstyle default lang=de\nshot a 0 2\nshot b 2 6\n"
                     "  say 1 2 by=Anna voice=v/a.wav Guten Abend\n"
                     "  say 2 3 voice=v/b.wav\n"
                     "  say 3 4 by=Anna lang=en caption=off volume=0.5 Hello\n"
                     "  say 3 4 only a title\n", &film, &error), "%s", error.c_str());
    CHECK(film.speeches.size() == 3 && film.titles.size() == 2, "%zu lines are said, %zu read", film.speeches.size(),
          film.titles.size());
    if (film.speeches.size() != 3) return;
    const Speech &first = film.speeches[0], &last = film.speeches[2];
    CHECK(first.speaker == "Anna" && first.voice == "v/a.wav" && first.lang == "de" && near(first.start, 3) && first.captioned,
          "who, with what, when");
    CHECK(!film.speeches[1].captioned && film.speeches[1].text.empty(), "a voice alone has no caption");
    CHECK(last.lang == "en" && !last.captioned && last.text == "Hello" && near(last.volume, 0.5), "own options win");
    expect_error("scene s\nshot a 0 2\n say 0 1 by=Anna\n", "say <start>");
    expect_error("scene s\nshot a 0 2\n say 0 1 by=Anna lang=fr Bonjour\n", "de or en");
}

void test_cuts_and_footage() {
    Film film;
    std::string error;
    CHECK(parse_film("shot a 0 2 fade_in=0.5 from=1,1,1 fade_out=1 to=1,0,0\n  footage parts/a.mp4 offset=1 end=hold\n",
                     &film, &error), "a footage shot needs no scene: %s", error.c_str());
    if (film.shots.empty()) return;
    const Shot &shot = film.shots[0];
    CHECK(near(shot.fade_in_from[2], 1) && near(shot.fade_out_to[0], 1) && near(shot.fade_out_to[1], 0), "fade colours");
    CHECK(shot.footage && shot.footage->file == "parts/a.mp4" && near(shot.footage->offset, 1) &&
              shot.footage->ending == Ending::HOLD && shot.scene.empty(), "footage");
    expect_error("scene s\nshot a 0 2 from=2,0,0\n", "r,g,b");
    expect_error("scene s\nfootage a.mp4\nshot a 0 2\n", "into a shot");
    expect_error("shot a 0 2\n footage a.mp4 white=0.5\n", "material");
    expect_error("scene s\nshot a 0 2\n say 0 1 algin=left Hi\n", "unknown title option");
    expect_error("scene s\nshot a 0 2\n say 0 1 style=nope Hi\n", "no style");
    expect_error("scene s\nshot a 0 2\n say 0 1 color=1,1 Hi\n", "number(s)");
}

// 0.2 - 0.1 is a hair less than one picture at 10 fps.
void test_short_shots() {
    Film film;
    std::string error;
    CHECK(parse_film("fps 10\nscene s\nshot a 0 0.1\nshot b 0.1 0.2\nshot c 0.2 0.3\n", &film, &error), "%s",
          error.c_str());
    CHECK(film.pictures() == 3 && film.picture_at(0.1) == 1, "one picture each: %d", film.pictures());
}

// 15.6 - 15 is a hair less than 0.6: picture 468 once counted as dissolving,
// while the shot before had only been taken up to 467.
void test_dissolve_end() {
    Film film;
    std::string error;
    CHECK(parse_film("fps 30\nscene s\nshot a 0 15\nshot b 15 20 dissolve=0.6\n", &film, &error), "%s",
          error.c_str());
    CHECK(film.dissolved_at(film.shots[1]) == 468, "18 pictures dissolve: up to %d", film.dissolved_at(film.shots[1]));
    CHECK(film.dissolved_at(film.shots[0]) == 0, "a hard cut dissolves nothing");
}

void test_marks() {
    Film film;
    std::string error;
    CHECK(parse_film("scene s\ntempo 60 4\nmark hit every=1bar from=1beat to=12\nshot a 0 12\n  pulse cam.fov 1 on hit\n",
                     &film, &error), "%s", error.c_str());
    const std::vector<double> &times = film.shots[0].pulses[0].times;
    CHECK(times.size() == 3 && near(times[0], 1) && near(times[2], 9), "a repeated mark: %zu", times.size());
}

void test_curves() {
    Track track;
    track.keys = { { 0, { { 0.0f }, "", false } }, { 1, { { 10.0f }, "", false } },
                   { 2, { { 10.0f }, "", false } }, { 3, { { 20.0f }, "", false } } };
    std::vector<float> v;
    float highest = 0, previous = 0;
    bool monotone = true;
    for (int i = 0; i <= 300; ++i) {
        sample_track(track, i / 100.0, nullptr, &v);
        monotone &= v[0] >= previous - 1e-3f;
        previous = v[0];
        highest = std::fmax(highest, v[0]);
    }
    CHECK(monotone && highest <= 20.0001f, "smooth never swings past a key");
    sample_track(track, 1.5, nullptr, &v);
    CHECK(near(v[0], 10), "a resting stretch rests: %g", v[0]);
    sample_track(track, 0.01, nullptr, &v);
    CHECK(v[0] < 0.05f, "starts gently: %g", v[0]);
    track.ease = Ease::LINEAR;
    sample_track(track, 0.5, nullptr, &v);
    CHECK(near(v[0], 5), "linear %g", v[0]);
    track.ease = Ease::HOLD;
    sample_track(track, 0.9, nullptr, &v);
    CHECK(near(v[0], 0), "hold %g", v[0]);

    Track follow;
    follow.keys = { { 0, { { 1.0f, 0.0f, 0.0f }, "Box", true } } };
    const NodePlace place = [](const std::string &name, float out[3]) {
        out[0] = 5; out[1] = 6; out[2] = 7;
        return name == "Box";
    };
    CHECK(sample_track(follow, 0, place, &v) && near(v[0], 6) && near(v[2], 7), "node plus offset");

    Pulse pulse;
    pulse.times = { 1.0 };
    pulse.decay = 0.5;
    CHECK(near(pulse_level(pulse, 0.9), 0) && near(pulse_level(pulse, 1.0), 1), "pulse starts on its time");
    CHECK(near(pulse_level(pulse, 1.5), std::exp(-1.0)), "pulse decays");
}

void test_pixels() {
    Picture out = without_alpha({ 1, 2, 3, 255, 4, 5, 6, 0 });
    CHECK(out == Picture({ 1, 2, 3, 4, 5, 6 }), "only the alpha goes");
    const float none[3] = { 0, 0, 0 }, red[3] = { 1, 0, 0 };
    fade(&out, 0, none);
    CHECK(out[0] == 0, "faded out");
    Picture grey(6, 100);
    fade(&grey, 0, red);
    CHECK(grey[0] == 255 && grey[1] == 0 && grey[5] == 0, "faded to a colour");
    grey.assign(6, 100);
    fade(&grey, 0.5f, red);
    CHECK(grey[0] >= 177 && grey[0] <= 178 && grey[1] == 50, "half way to a colour: %d %d", grey[0], grey[1]);
}

const char *const VIDEOS = R"(
fps 10
scene s
video lid.screen rec/a.mp4
video wall.daimat slides end=loop fps=2 white=0.5 aspect=16:9

shot one 0 2
shot two 2 4
  video lid.screen b.mp4 at=0.5 offset=1 speed=2 end=hold
)";

void test_videos() {
    Film film;
    std::string error;
    CHECK(parse_film(VIDEOS, &film, &error), "videos parse: %s", error.c_str());
    if (film.shots.size() != 2 || film.videos.size() != 2 || film.shots[1].videos.size() != 1) return;
    const Video &wall = film.videos[1], &own = film.shots[1].videos[0];
    CHECK(wall.ending == Ending::LOOP && near(wall.fps, 2) && near(wall.white, 0.5) && near(wall.aspect, 16.0 / 9),
          "options of a video");
    CHECK(film.videos[0].ending == Ending::UNSAID && near(film.videos[0].at, 0), "what a video is without options");
    CHECK(near(own.at, 2.5) && near(own.offset, 1) && near(own.speed, 2), "at= counts from the shot's start");

    const std::vector<const Video *> first = videos_of(film, film.shots[0]), second = videos_of(film, film.shots[1]);
    CHECK(first.size() == 2 && first[0] == &film.videos[0], "a shot without its own plays the film's");
    CHECK(second.size() == 2 && second[0] == &own && second[1] == &wall, "a shot's video wins for its material");

    CHECK(video_picture(own, 2.0, 100, 10) == 10, "before at= the picture at offset= stands");
    CHECK(video_picture(own, 3.0, 100, 10) == 20, "half a second at speed 2 is one of the recording");
    CHECK(video_picture(own, 60.0, 100, 10) == 99, "hold keeps the last picture");
    CHECK(video_picture(wall, 3.0, 4, 2) == 2 && video_picture(wall, 5.0, 4, 2) == 2 &&
          video_picture(wall, 4.0, 4, 2) == 0, "loop starts over");
    const Video plain;
    int wrong = 0;
    for (int i = 0; i < 3000; ++i) wrong += video_picture(plain, i / 30.0, 3000, 30) != i;
    CHECK(wrong == 0, "at equal rates every film picture has its own recording picture, %d wrong", wrong);

    expect_error("scene s\nvideo a\nshot a 0 1\n", "video <material>");
    expect_error("scene s\nshot a 0 1\n video m f end=stop\n", "video options");
    expect_error("scene s\nshot a 0 1\n video m f speed=0\n", "speed=");
    expect_error("scene s\nshot a 0 1\n video m f\n video m g\n", "already has a video");
}

void test_display_size() {
    uint32_t w = 0, h = 0;
    display_size(1920, 1080, 1.5, &w, &h);
    CHECK(w == 1920 && h == 1280, "16:9 on 3:2 gets borders above and below, %ux%u", w, h);
    display_size(1000, 1000, 2.0, &w, &h);
    CHECK(w == 2000 && h == 1000, "a square on 2:1 gets borders left and right, %ux%u", w, h);
    display_size(1280, 800, 0, &w, &h);
    CHECK(w == 1280 && h == 800, "an unknown surface keeps the picture's shape");
    display_size(1920, 1280, 1.5005, &w, &h);
    CHECK(w == 1920 && h == 1280, "a hair off is no border, %ux%u", w, h);
}

}  // namespace

// The options a sequence in the running game uses, and the eyelids of a blink.
void test_sequence_options() {
    Film film;
    std::string error;
    const char *text = "scene scenes/a.daidalos\n"
                       "shot a 0 4 from_player=1\n"
                       "  cam.space Boat\n"
                       "shot b 4 8 blink=1 to_player=2\n"
                       "shot c 8 12 blink=2 tired=1\n";
    CHECK(parse_film(text, &film, &error), "sequence options parse: %s", error.c_str());
    CHECK(near(film.shots[0].from_player, 1) && near(film.shots[1].to_player, 2), "handover times");
    CHECK(film.shots[2].tired && !film.shots[1].tired, "a tired blink");
    CHECK(lids_at(film, 2) == 0 && lids_at(film, 4) == 1 && lids_at(film, 8) == 1, "shut at the cuts");
    CHECK(lids_at(film, 3.6) > 0 && lids_at(film, 3.6) < 1 && lids_at(film, 4.6) == 0, "closes and opens");
    // the tired eyes sink again after half opening
    CHECK(lids_at(film, 8.65) > lids_at(film, 8.45), "a heavy blink sags");
    CHECK(!parse_film("scene s\nshot a 0 1\nshot b 1 2 blink=3\n", &film, &error) &&
          error.find("blink") != std::string::npos, "a blink longer than its shots");
}

int main() {
    test_times();
    test_parse();
    test_titles();
    test_speeches();
    test_cuts_and_footage();
    test_errors();
    test_examples();
    test_short_shots();
    test_dissolve_end();
    test_marks();
    test_curves();
    test_pixels();
    test_videos();
    test_display_size();
    test_sequence_options();
    std::printf("film: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
