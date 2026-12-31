// The CAD kernel against formulas: volumes, areas, boxes, constraints, errors.
//
//   ./build/test_cad

#include "cad_files.hpp"

#include "cad/assembly.hpp"
#include "cad/expression.hpp"

#include <cstdio>

using namespace daicad;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s\n", std::string(what).c_str()); } \
} while (0)

namespace {

bool near(double got, double want, double relative) { return std::fabs(got - want) <= relative * (1 + std::fabs(want)); }

const std::string PLATE = R"({"name":"plate","material":"aluminium","params":{"w":60,"h":40,"t":5,"d":6},
  "features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":["w","h"]}]},"height":"t"},
              {"type":"hole","offset":"t","at":[[10,10],["w-10","h-10"]],"d":"d"}]})";

/* Every case is one solid with a volume a formula knows. */
struct Case {
    const char *name;
    double volume, area;    /* area 0 = not checked */
    size_t faces;
    const char *recipe;
};

const double R20 = 10 - 10 * std::tan(radians(20));

const Case CASES[] = {
    { "box", 12000, 3800, 6,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[40,30]}]},"height":10}]})" },
    { "plate with holes", 12000 - 2 * PI * 9 * 5, 4800 - 36 * PI + 1000 + 60 * PI, 10, nullptr },
    { "cone by draft", PI * 10 / 3 * (100 + 10 * R20 + R20 * R20), 0, 4,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"circle","r":10}]},"height":10,"draft":20}]})" },
    { "torus by revolving", 2 * PI * PI * 20 * 25, 4 * PI * PI * 20 * 5, 4,
      R"({"features":[{"type":"revolve","sketch":{"shapes":[{"type":"circle","at":[20,0],"r":5}]}}]})" },
    { "sphere", 4.0 / 3 * PI * 1000, 400 * PI, 2,
      R"({"features":[{"type":"revolve","sketch":{"shapes":[{"type":"path","start":[0,-10],"to":[{"to":[0,10],"center":[0,0]}]}]}}]})" },
    { "swept pipe", PI * (25 - 12.25) * (60 + PI * 10), 0, 14,
      R"({"features":[{"type":"sweep","sketch":{"shapes":[{"type":"circle","r":5},{"type":"circle","r":3.5}]},
          "path":{"plane":"XZ","start":[0,0],"to":[[0,30],{"to":[20,50],"r":20,"ccw":false},[50,50]]}}]})" },
    { "ball shaped hollow", 27000 - 4.0 / 3 * PI * 512, 5400 + 256 * PI, 8,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[30,30]}]},"height":30},
          {"type":"body","mode":"cut","move":[15,15,15],"features":[{"type":"revolve",
           "sketch":{"shapes":[{"type":"path","start":[0,-8],"to":[{"to":[0,8],"center":[0,0]}]}]}}]}]})" },
    { "boss and slot", 10000 - (PI * 4 + 60) * 20, 0, 14,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[40,20]}]},"height":10},
          {"type":"extrude","sketch":{"offset":10,"shapes":[{"type":"rect","size":[10,20]}]},"height":10},
          {"type":"extrude","mode":"cut","sketch":{"plane":"XZ","shapes":[{"type":"slot","from":[15,5],"to":[30,5],"d":4}]},"height":-20}]})" },
    { "countersunk and blind holes",
      /* 40x40x10, a 90 degree countersink 6 -> 12 through, and a blind hole with a drill point */
      16000 - (PI * 9 * 10 + PI * 3 / 3 * (36 + 18 + 9) - PI * 9 * 3) - (PI * 4 * 6 + PI * 4 / 3 * 2 / std::tan(radians(59))), 0, 0,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[40,40]}]},"height":10},
          {"type":"hole","offset":10,"at":[[10,10]],"d":6,"countersink":{"d":12}},
          {"type":"hole","offset":10,"at":[[30,30]],"d":4,"depth":6}]})" },
    { "chamfered box rim", 40 * 30 * 10 - (70 * 4 - 4 * 8 / 3.0), 0, 10,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[40,30]}]},"height":10,"chamfer":{"top":2}}]})" },
    { "filleted disc rim", PI * 100 * 10 - (4 - PI) / 4 * 4 * 2 * PI * (10 - 2 * (10 - 3 * PI) / (3 * (4 - PI))), 0, 0,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"circle","r":10}]},"height":10,"fillet":{"top":2}}]})" },
    { "crossed bore", PI * 100 * 40 - 0 /* measured below */, 0, 6,
      R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"circle","r":10}]},"height":40},
          {"type":"hole","plane":"YZ","offset":15,"at":[[0,20]],"d":8}]})" },
};

/* The volume a hole of radius r takes from a cylinder of radius R it crosses at
 * right angles, from the axis outwards to one side. */
double half_bore(double r, double R) {
    double sum = 0;
    const int steps = 200000;
    for (int i = 0; i < steps; ++i) {
        const double y = -r + (i + 0.5) * 2 * r / steps;
        sum += 2 * std::sqrt(r * r - y * y) * std::sqrt(R * R - y * y) * 2 * r / steps;
    }
    return sum;
}

void shapes_against_formulas() {
    const test::Folder folder;
    for (const Case &c : CASES) {
        const std::string name = c.name;
        const bool bore = name == "crossed bore";
        Part part;
        std::string error;
        if (!build_part(c.recipe ? c.recipe : PLATE, {}, part, &error)) {
            CHECK(false, name + ": " + error);
            continue;
        }
        /* The bore starts at x = 15 and runs through everything towards -x. */
        const double volume = bore ? c.volume - 2 * half_bore(4, 10) : c.volume;
        CHECK(near(part.measures.volume, volume, 1e-5), name + " volume " + std::to_string(part.measures.volume) +
                                                            " instead of " + std::to_string(volume));
        if (c.area > 0)
            CHECK(near(part.measures.area, c.area, 1e-4), name + " area " + std::to_string(part.measures.area));
        if (c.faces) CHECK(part.brep.faces.size() == c.faces, name + " faces " + std::to_string(part.brep.faces.size()));
        const std::string step = folder.file("part.step"), stl = folder.file("part.stl");
        CHECK(save_part(part, step, &error) && save_part(part, stl, &error), name + " export: " + error);
        std::string why = test::check_step(step, part.brep);
        CHECK(why.empty(), name + " STEP " + why);
        why = test::check_stl(stl, part.measures.volume, 0.01);
        CHECK(why.empty(), name + " STL " + why);
    }
}

void awkward_shapes() {
    const std::string box = R"({"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[30,20]}]},"height":10})";
    const auto with = [&box](const std::string &feature) { return R"({"features":[)" + box + "," + feature + "]}"; };
    Part part;
    std::string error;
    /* A bore lying wholly inside, turned on its side: a cavity, not a second part. */
    CHECK(build_part(with(R"({"type":"extrude","mode":"cut","sketch":{"shapes":[{"type":"circle","d":8}]},
                             "height":20,"rotate":[0,90,0],"move":[5,10,5]})"), {}, part, &error), "inner bore: " + error);
    CHECK(part.brep.shells.size() == 2 && part.brep.shells[0].cavity != part.brep.shells[1].cavity, "one solid, one cavity");
    CHECK(near(part.measures.volume, 6000 - PI * 16 * 20, 1e-5), "cavity volume");
    CHECK(build_part(with(R"({"type":"extrude","sketch":{"offset":10,"shapes":[{"type":"rect","size":[30,20]}]},"height":5})"),
                     {}, part, &error) && part.brep.faces.size() == 6, "flush boxes merge into one: " + error);
    CHECK(!build_part(with(R"({"type":"extrude","sketch":{"shapes":[{"type":"rect","at":[30,20],"size":[10,10]}]},"height":10})"),
                      {}, part, &error) && error.find("edge or a point") != std::string::npos,
          "parts meeting in an edge are refused: " + error);
    CHECK(!build_part(with(R"({"type":"hole","offset":10,"at":[[3,10]],"d":6})"), {}, part, &error),
          "a bore touching the wall is refused");
}

void parameters_rebuild_the_part() {
    Part part;
    std::string error;
    CHECK(build_part(PLATE, { { "w", 80 }, { "d", 8 } }, part, &error), "override: " + error);
    CHECK(near(part.measures.volume, 80 * 40 * 5 - 2 * PI * 16 * 5, 1e-6), "a changed dimension gives a new part");
    CHECK(near(part.measures.high.x, 80, 1e-9), "box follows the parameter");
    CHECK(near(part.grams(), part.measures.volume * 0.0027, 1e-12), "mass from the material");
    CHECK(!build_part(PLATE, { { "nope", 1 } }, part, &error) && error.find("nope") != std::string::npos,
          "an override without a parameter is refused");
}

const std::string DRAWN = R"({"params":{"len":50,"wid":30},"features":[{"type":"extrude","height":4,"sketch":{
  "points":{"a":[1,1],"b":[45,2],"c":[47,28],"d":[0,33],"o":[20,12]},
  "lines":{"ab":["a","b"],"bc":["b","c"],"cd":["c","d"],"da":["d","a"]},
  "circles":{"h":{"center":"o","r":3}},
  "constraints":[["fix","a",[0,0]],["horizontal","ab"],["vertical","bc"],["horizontal","cd"],["vertical","da"],
    ["length","ab","len"],["distance","a","d","wid"],["radius","h",6],["distance","o","da",15],
    ["distance","o","ab","wid/2"]]}}]})";

void constraints_move_the_drawing() {
    Part part;
    std::string error;
    CHECK(build_part(DRAWN, {}, part, &error), "constrained sketch: " + error);
    CHECK(near(part.measures.volume, (50 * 30 - 36 * PI) * 4, 1e-6), "dimensions win over the rough drawing");
    CHECK(part.sketches.size() == 1 && part.sketches[0].second == 0, "fully constrained");
    CHECK(build_part(DRAWN, { { "len", 70 } }, part, &error) && near(part.measures.high.x, 70, 1e-6),
          "a dimension drives the sketch: " + error);
    std::string broken = DRAWN;
    broken.replace(broken.find("[\"radius\",\"h\",6]"), 16, "[\"radius\",\"h\",6],[\"length\",\"cd\",20]");
    CHECK(!build_part(broken, {}, part, &error) && error.find("constraints") != std::string::npos,
          "contradicting dimensions are reported: " + error);
}

void bad_recipes_say_what_is_wrong() {
    struct Bad { const char *recipe, *word; };
    const Bad bad[] = {
        { R"({"features":[]})", "feature" },
        { R"({"features":[{"type":"loft"}]})", "unknown feature" },
        { R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[10,"x"]}]},"height":1}]})", "'x'" },
        { R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"path","start":[0,0],"to":[[10,10],[10,0],[0,10]]}]},"height":1}]})", "" },
        { R"({"features":[{"type":"hole","at":[[0,0]],"d":3,"depth":2}]})", "first feature" },
        { R"({"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[10,10],"fillet":9}]},"height":1}]})", "longer than an edge" },
        { R"({"color":"red","features":[]})", "#rrggbb" },
        { R"({"params":{"a":"b","b":"a"},"features":[{}]})", "itself" },
    };
    for (const Bad &b : bad) {
        Part part;
        std::string error;
        const bool built = build_part(b.recipe, {}, part, &error);
        CHECK(!built && error.find(b.word) != std::string::npos, std::string("refused with '") + b.word + "': " + error);
    }
}

/* A pump: a motor lying on its base, a box across both. A corner of the box ends a hair
 * beside an edge of the cylinder, which used to leave a face with a spike and an open solid. */
void a_corner_beside_an_edge() {
    Part part;
    std::string error;
    CHECK(build_part(R"({"features":[
        {"type":"extrude","height":84,"sketch":{"shapes":[{"type":"rect","at":[-95,0],"size":[190,380],"fillet":8}]}},
        {"type":"extrude","height":340,"rotate":[90,0,0],"move":[0,360,150],"sketch":{"shapes":[{"type":"circle","d":170}]}},
        {"type":"extrude","height":90,"move":[0,60,200],"sketch":{"shapes":[{"type":"rect","at":[-60,0],"size":[120,90],"fillet":10}]}}]})",
                     {}, part, &error), "pump: " + error);
    const test::Folder folder;
    const std::string step = folder.file("pump.step");
    CHECK(save_part(part, step, &error), "pump export: " + error);
    const std::string why = test::check_step(step, part.brep);
    CHECK(why.empty(), "pump STEP " + why);
}

/* A 10 mm cube and a pin; the pin stands in a group that is turned and moved. */
std::string pin_in_a_group(double x) {
    return R"({"name":"rig","parts":[
        {"name":"cube","material":"steel","color":"#336699","features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[10,10]}]},"height":10}]},
        {"name":"pin","opacity":0.5,"features":[{"type":"extrude","sketch":{"shapes":[{"type":"rect","size":[2,2]}]},"height":20}]}],
      "children":[{"name":"left","part":0},{"name":"right","part":0,"move":[30,0,0]},
        {"name":"arm","rotate":[0,90,0],"move":[)" + std::to_string(x) + R"(,4,6],"children":[{"name":"pin","part":1,"rotate":[0,0,90],"move":[2,0,0]}]}]})";
}

void assemblies_place_and_collide() {
    const test::Folder folder;
    Assembly assembly;
    std::string error;
    CHECK(build_assembly(pin_in_a_group(5), assembly, &error), "assembly: " + error);
    const AssemblyMeasures m = measure(assembly);
    CHECK(m.placed == 3 && near(m.grams, 2 * 7.85, 1e-9), "two cubes of steel and a pin of nothing known");
    /* The pin lies along x from 5 to 25, inside the left cube for 5 mm. */
    CHECK(near(m.high.x, 40, 1e-9) && near(m.low.x, 0, 1e-9), "box of the whole");
    const std::vector<Overlap> found = overlaps(assembly, 0.1);
    CHECK(found.size() == 1 && found[0].first == "left" && found[0].second == "arm/pin", "one overlap, named by its path");
    CHECK(!found.empty() && near(found[0].volume, 5 * 2 * 2, 1e-6), "shares 20 mm^3");
    CHECK(build_assembly(pin_in_a_group(10), assembly, &error) && overlaps(assembly, 0.1).empty(), "touching is no overlap");
    const std::string step = folder.file("rig.step"), glb = folder.file("rig.glb");
    CHECK(save_assembly(assembly, step, &error) && save_assembly(assembly, glb, &error), "assembly export: " + error);
    const std::string text = test::slurp(step);
    CHECK(test::count_of(text, "MANIFOLD_SOLID_BREP(") == 2, "a part used twice is written once");
    CHECK(test::count_of(text, "NEXT_ASSEMBLY_USAGE_OCCURRENCE(") == 4, "three on top, one in the group");
    CHECK(test::count_of(text, "COLOUR_RGB(") == 2 && test::count_of(text, "SURFACE_STYLE_TRANSPARENT(") == 1, "looks");
    CHECK(!save_assembly(assembly, folder.file("rig.stl"), &error), "an assembly is no STL");
    std::string bad = pin_in_a_group(0);
    bad.replace(bad.find("\"part\":1"), 8, "\"part\":7");
    CHECK(!build_assembly(bad, assembly, &error) && error.find("no such part") != std::string::npos, "wrong index: " + error);
}

void formulas() {
    const Lookup none = [](const std::string &n, double *, std::string *e) { *e = "unknown " + n; return false; };
    double v = 0;
    std::string error;
    CHECK(evaluate("2+3*4^2/8 - -1", none, &v, &error) && near(v, 9, 1e-12), "precedence");
    CHECK(evaluate("max(sin(30)*10, sqrt(16)) + pi", none, &v, &error) && near(v, 5 + PI, 1e-12), "functions in degrees");
    CHECK(!evaluate("1/0", none, &v, &error) && !evaluate("2+", none, &v, &error), "no infinities, no half formulas");
}

}  // namespace

int main() {
    shapes_against_formulas();
    awkward_shapes();
    parameters_rebuild_the_part();
    constraints_move_the_drawing();
    bad_recipes_say_what_is_wrong();
    a_corner_beside_an_edge();
    assemblies_place_and_collide();
    formulas();
    std::printf("test_cad: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
