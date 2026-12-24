// The film file without a renderer: times, statements, curves, pulses and how
// pictures are averaged.
//
//   ./build/test_film

#include "curve.hpp"
#include "parse.hpp"
#include "pixels.hpp"
#include "time_value.hpp"

#include <cmath>
#include <cstdio>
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
    CHECK(film.captions.size() == 1 && film.captions[0].text == "Hello = world # not a comment",
          "subtitle text as typed: '%s'", film.captions.empty() ? "" : film.captions[0].text.c_str());
    CHECK(near(film.tracks[0].keys[1].time, 6), "a global track spans the film");
}

void expect_error(const char *text, const char *part) {
    Film film;
    std::string error;
    CHECK(!parse_film(text, &film, &error) && error.find(part) != std::string::npos, "expected '%s', got '%s'", part,
          error.c_str());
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

// 0.2 - 0.1 is a hair less than one picture at 10 fps.
void test_short_shots() {
    Film film;
    std::string error;
    CHECK(parse_film("fps 10\nscene s\nshot a 0 0.1\nshot b 0.1 0.2\nshot c 0.2 0.3\n", &film, &error), "%s",
          error.c_str());
    CHECK(film.pictures() == 3 && film.picture_at(0.1) == 1, "one picture each: %d", film.pictures());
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
    std::vector<uint8_t> black(4, 0), white(4, 255);
    Average average;
    Picture out;
    for (int value = 0; value < 256; ++value) {
        std::vector<uint8_t> one(4, (uint8_t)value);
        average.start(1);
        average.add(one);
        average.finish(&out);
        if (out[0] != value) { CHECK(false, "one picture stays: %d -> %d", value, out[0]); return; }
    }
    CHECK(true, "one picture stays as it is");
    average.start(1);
    average.add(black);
    average.add(white);
    average.finish(&out);
    CHECK(out[0] >= 186 && out[0] <= 189, "half black half white in light is 188, got %d", out[0]);

    const size_t many = 30000;
    average.start(many);
    average.add(std::vector<uint8_t>(many * 4, 20));
    average.add(std::vector<uint8_t>(many * 4, 21));
    average.finish(&out);
    double mean = 0;
    for (uint8_t v : out) mean += v;
    mean /= (double)out.size();
    CHECK(mean > 20.4 && mean < 20.6, "a tone between two bytes survives as a mix of both, got %.2f", mean);
    fade(&out, 0);
    CHECK(out[0] == 0, "faded out");
}

}  // namespace

int main() {
    test_times();
    test_parse();
    test_errors();
    test_short_shots();
    test_marks();
    test_curves();
    test_pixels();
    std::printf("film: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
