# Changelog

One section per release, newest first; its text becomes the GitHub release
notes (`tools/release/package.py`).

## Unreleased

- CAD: exact parts in millimetres from dimensioned sketches (extrude, revolve, sweep, holes, chamfers,
  fillets, booleans), by recipe or `kit.cad` script; STEP, STL, volume and mass (`cad.build`,
  `cad.render`, `docs/CAD.md`).
- Rain: many fine drops instead of few long lines, just as heavy; a torch in the hand or lightning no
  longer makes them glare, and they show by moonlight too.
- No more crash when a scene with decals is left for one without any.

- Web export: a first visit loads in about two thirds of the time. Source pictures no longer travel
  along, scenes compile a quarter of the shader variants, and no frame stalls while driving: every
  texture of the project is made at export and the threads got an allocator that does not queue.

- Scripts start in under a millisecond and take about a third of the memory: the parts of `kit`
  are loaded when a script first names one of them.

- Spline rig: `kit.spline` lays a tail, neck or cable on a curve through nodes or points, `kit.tentacle`
  follows one with `path`, and a recipe animates a chain with a `spline` track (`docs/FIGURES.md`).
- Script calls no longer drop every number after the 32nd.
- Vehicles: `kit.drive` drives one from keys or pad, with tyre marks, engine and skid sound; antilock
  brakes and traction control wheel by wheel, tyre grip as a setting, slip and load of every wheel for
  scripts, smoke and dust from sliding tyres, snow and sand as surfaces (`docs/SCRIPTING.md`, Vehicles).
  `examples/proving_ground` is a track to try it all on.
- Scenes with a thousand nodes tick four times as fast, stacks fall asleep, and `scene.add_many` adds
  a list of nodes with one save.
- `kit.follow` keeps the camera in front of walls (`clear`) and turns it over with a car in a loop (`lean`).
- `project.set` names the finished game and the scene it starts with; `export` refuses a game whose
  start scene is empty (`docs/EXPORT.md`).
- A motion library of 232 clips for every two legged figure, found by German or English words,
  new ones from a sentence, `model.rig` for models without a skeleton, mouth shapes from speech
  (`docs/MOTION.md`).
- Clips fade into each other and take the upper body from a second one (`kit.clip`, `<node>.anim`).
- Figures: ladders, vents, leaps, edges, stairs and powered lifts as ways for walkers, paths on
  moving floors, feet planted on the ground (crawlers on their arms), heads that look and hands
  that grip (`docs/FIGURES.md`). Blocks for leap-and-cling fights, hit zones, guns, big swimmers
  and a director that paces the scares.
- Glass bends light, swallows it by its thickness and blurs it when rough; cracks and running drops
  per node (`docs/GLASS.md`). Black behind clear glass stays black.
- Slime that creeps up a pipe, fills a tank or runs down a wall, driven by a pump in a script
  (`docs/SLIME.md`, `kit.slime`). Colour, clearness and glow make it honey, oil or lava.
- Decals: any picture on any surface, moving ones too, laid, stuck and faded by scripts, footprints
  included (`docs/DECALS.md`). Textures with an `opacity`, words and runs draw them (`docs/DAITEX.md`).
- Rust, wet and oil that follow the shape of a model: `"weathered"` in a recipe's material
  (`docs/MODELLING.md`).
- Light bounces off surfaces live, also from lamps that move or flicker, without baking:
  `bounce=off|medium|high|auto`, on at quality high and ultra with a graphics card of its own
  (`docs/LIGHTING.md`).
- Fire, smoke, sparks, snow and dust as parts of a scene: smoke takes the light and the
  shadows of the scene and throws one, fires light their surroundings, sparks bounce
  (`docs/EFFECTS.md`). `light.flicker` for any lamp, `light.shadow` for point lamps that
  walls shall stop.
- Leaves, needles and other cut-out surfaces throw shadows with their holes in them.
- Charred wood with embers in its cracks as a property of a material (`charred`, `embers`).
- Screens that show a camera, a thing or an interface live, also as a picture tube
  (`docs/SCREENS.md`).
- Mirrors that show the scene live at every quality (`screen.mirror`), and
  `renderer.unseenByPlayer` for the player's own body in them (`docs/MIRRORS.md`).
- Folders with a file named `.noexport` stay out of the exported game (`docs/EXPORT.md`).
- Looks by name: `look=cinema`, `look=lamplight`, `look=plain`, and `warmth`, `tint` for single
  steps (`docs/POSTFX.md`). Films wear `cinema` and focus on the subject of a shot by themselves;
  `effects look=plain` gives the picture of before (`docs/FILM.md`).
- Haze without a colour of its own takes the painted sky's in every direction (`docs/LAND.md`).
- A still or a short part of a film renders without playing the sound of all of it first.
- Films gather the many frames of a picture on the graphics card, in finer light and with the
  tone curve of film stock, halation, split tones and soft grain; more looks (`docs/FILM.md`,
  `docs/POSTFX.md`). What moves is shown between two ticks, so slow motion glides.
- Motion blur by the way of every pixel (`motion_blur`, `docs/RENDERING.md`). Sparks and rain run
  aslant when the camera travels. Camera shake and rain move on between two ticks.

## 2026.12.26-1

First numbered release, with a Windows package. The last editor served before
it was 2026.08.26-6.

- For AI agents: `dai`, the whole engine without a GUI, by command line or MCP
  (`docs/AGENT_API.md`).
- Rendering: quality levels, ambient occlusion, traced reflections, temporal
  anti-aliasing, area lamps, baked light and reflection probes, levels of detail
  (`docs/RENDERING.md`, `docs/LIGHTING.md`).
- Worlds: terrain, water and forests as parts of a scene (`docs/LAND.md`),
  mountains with layered rock, growth and snow, heaped clouds and translucent
  leaves, modelling from text recipes and an asset library
  (`docs/MODELLING.md`, `docs/ASSET_LIBRARY.md`).
- Games: game API, friction and surfaces, vehicles (`docs/GAME_API.md`,
  `docs/SCRIPTING.md`). Jolt is gone, the physics engine is Talos.
- Films with titles, colour grade, sound and music (`docs/FILM.md`,
  `docs/SOUND.md`).
- `dai --version`, the command `version`, and version numbers in the Windows
  file properties.
- Releases and editor updates now come from GitHub releases
  (`docs/RELEASING.md`).

Moving a game from an older engine copy: `docs/MIGRATING.md`.
