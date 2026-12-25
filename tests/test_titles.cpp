// Titles of a film without a renderer: where letters stand, how words arrive,
// what lands on the picture, and what film.check says.
//
//   ./build/test_titles          (needs a system font; DAI_FONT names one)

#include "check_titles.hpp"
#include "parse.hpp"
#include "title/layout.hpp"
#include "title/mask.hpp"
#include "title/motion.hpp"
#include "title/paint.hpp"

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

const int WIDTH = 640, HEIGHT = 360;
const uint8_t GREY = 100;

Film film_of(const std::string &says) {
    Film film;
    std::string error;
    CHECK(parse_film("size 640x360\nfps 30\nscene s\nshot a 0 10\n" + says, &film, &error), "%s", error.c_str());
    return film;
}

Picture grey() { return Picture((size_t)WIDTH * HEIGHT * 3, GREY); }

Picture drawn(Titles &titles, double time) {
    Picture picture = grey();
    std::string error;
    CHECK(titles.draw(time, WIDTH, HEIGHT, &picture, &error), "%s", error.c_str());
    return picture;
}

struct Ink {
    int left = WIDTH, right = -1, top = HEIGHT, bottom = -1, brightest = 0, darkest = 255;
};

Ink ink_of(const Picture &picture) {
    Ink ink;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const int v = picture[(size_t)(y * WIDTH + x) * 3];
            ink.brightest = std::max(ink.brightest, v);
            ink.darkest = std::min(ink.darkest, v);
            if (std::abs(v - GREY) < 60) continue;
            ink.left = std::min(ink.left, x);
            ink.right = std::max(ink.right, x);
            ink.top = std::min(ink.top, y);
            ink.bottom = std::max(ink.bottom, y);
        }
    return ink;
}

Ink ink_of_film(const std::string &says, double time) {
    const Film film = film_of(says);
    Titles titles(film.titles, ".");
    return ink_of(drawn(titles, time));
}

void test_position() {
    const Ink left = ink_of_film("say 0 4 size=0.1 align=left x=0.25 y=0.5 enter=cut Hello\n", 2);
    CHECK(left.left >= 160 && left.left <= 170, "left aligned starts at x: %d", left.left);
    CHECK((left.top + left.bottom) / 2 > 165 && (left.top + left.bottom) / 2 < 195, "the middle sits at y");
    const Ink right = ink_of_film("say 0 4 size=0.1 align=right x=0.75 enter=cut shadow=0 Hello\n", 2);
    CHECK(right.right >= 470 && right.right <= 481, "right aligned ends at x: %d", right.right);
    const Ink centre = ink_of_film("say 0 4 size=0.1 enter=cut shadow=0 Hello\n", 2);
    CHECK(std::abs((centre.left + centre.right) / 2 - WIDTH / 2) <= 4, "centred: %d %d", centre.left, centre.right);
    const Ink rows = ink_of_film("say 0 4 size=0.1 y=0.5 enter=cut shadow=0 Hello\\nHello\n", 2);
    CHECK(rows.bottom - rows.top > 50, "two rows are higher than one: %d", rows.bottom - rows.top);
    const Ink wide = ink_of_film("say 0 4 size=0.1 enter=cut shadow=0 tracking=0.3 Hello\n", 2);
    CHECK(wide.right - wide.left > centre.right - centre.left + 30, "letter spacing widens");
}

void test_colour_shadow_ground() {
    const Ink white = ink_of_film("say 0 4 size=0.2 y=0.5 enter=cut shadow=0 HH\n", 2);
    CHECK(white.brightest == 255 && white.darkest >= GREY - 1, "white letters only: %d %d", white.brightest, white.darkest);
    const Ink shadow = ink_of_film("say 0 4 size=0.2 y=0.5 enter=cut shadow=1 HH\n", 2);
    CHECK(shadow.darkest < GREY - 25, "a shadow darkens around the letters: %d", shadow.darkest);
    const Film film = film_of("say 0 4 size=0.1 y=0.8 enter=cut ground=1 shadow=0 HH\n");
    Titles titles(film.titles, ".");
    const Picture picture = drawn(titles, 2);
    const size_t corner = (size_t)(HEIGHT - 2) * WIDTH * 3, top = (size_t)10 * WIDTH * 3;
    CHECK(picture[corner] < 5 && picture[top] == GREY, "the ground darkens below only: %d %d", picture[corner],
          picture[top]);
}

void test_motion() {
    const Film film = film_of("say 1 5 enter=rise,blur exit=fade pace=0.5 enter_time=0.5 exit_time=0.5 One Two\n");
    const Title &title = film.titles[0];
    CHECK(word_motion(title, 0, 0).opacity == 0 && word_motion(title, 0, 1).opacity == 1, "arrives");
    CHECK(word_motion(title, 1, 0.45).opacity == 0 && word_motion(title, 1, 1.2).opacity == 1, "the second waits");
    CHECK(word_motion(title, 0, 0.05).drop > 0.1f && word_motion(title, 0, 0.05).blur > 0.05f, "from below, blurred");
    CHECK(word_motion(title, 0, 1).drop == 0 && word_motion(title, 0, 1).blur == 0, "then at rest and sharp");
    CHECK(word_motion(title, 0, 3.9).opacity < 0.5f, "leaves");
    CHECK(std::fabs(readable_seconds(title, 2) - 2.75) < 1e-6, "%g", readable_seconds(title, 2));
}

// What a jump shows is what playing shows.
void test_jump_equals_play() {
    const Film film = film_of("say 0.5 3 size=0.08;0.12 tracking=-0.03;0 enter=rise,blur exit=blur pace=0.2 "
                              "color=1,1,1;0,0.5,1 ground=0.5 Grows and moves\n");
    Titles played(film.titles, "."), jumped(film.titles, ".");
    Picture last;
    for (int frame = 0; frame <= 40; ++frame) last = drawn(played, frame / 30.0);
    CHECK(last == drawn(jumped, 40 / 30.0), "frame 40 after playing equals frame 40 jumped to");
    CHECK(drawn(played, 0.6) == drawn(jumped, 0.6), "and back again");
}

void test_blur_keeps_light() {
    Mask mask;
    mask.reset(0, 0, 41, 41);
    mask.cover[20 * 41 + 20] = 1;
    blur(mask, 3.0f);
    double sum = 0;
    for (float c : mask.cover) sum += c;
    CHECK(std::fabs(sum - 1) < 0.01 && mask.cover[20 * 41 + 20] < 0.03f, "sum %g", sum);
}

std::string findings_of(const std::string &says) {
    const Film film = film_of(says);
    std::vector<Finding> findings;
    Report report(&findings, 1.0 / film.fps);
    std::string error, all;
    CHECK(judge_titles(film, ".", report, &error), "%s", error.c_str());
    for (const Finding &f : findings) all += f.kind + ": " + f.message + "\n";
    return all;
}

void test_check() {
    CHECK(findings_of("say 0 2 Fine words\n").empty(), "%s", findings_of("say 0 2 Fine words\n").c_str());
    const std::string out = findings_of("say 0 2 size=0.2 align=left x=0.8 Outside\n");
    CHECK(out.find("outside") != std::string::npos, "%s", out.c_str());
    const std::string over = findings_of("say 0 2 y=0.5 First one\nsay 1 3 y=0.51 Second one\n");
    CHECK(over.find("overlap") != std::string::npos, "%s", over.c_str());
    CHECK(findings_of("say 0 2 y=0.2 First one\nsay 1 3 y=0.8 Second one\n").empty(), "apart");
    CHECK(findings_of("say 0 2 y=0.5 First one\nsay 2 4 y=0.5 Second one\n").empty(), "one after the other");
    const std::string brief = findings_of("say 0 0.8 Far too many words to read\n");
    CHECK(brief.find("need 1.50 s") != std::string::npos, "%s", brief.c_str());
}

void test_missing_font() {
    const Film film = film_of("say 0 2 font=no/such.ttf Hi\n");
    Titles titles(film.titles, ".");
    std::string error;
    CHECK(!titles.open_all(&error) && error.find("no/such.ttf") != std::string::npos, "%s", error.c_str());
}

}  // namespace

int main() {
    test_missing_font();
    test_blur_keeps_light();
    test_motion();
    if (!dai_font_ui_path()) {
        std::printf("  (no system font: pictures skipped)\n");
    } else {
        test_position();
        test_colour_shadow_ground();
        test_jump_equals_play();
        test_check();
    }
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
