# INNEN M0 - the game's first three rooms, built through the bridge and then
# ASKED about: do the door sockets of two neighbours sit on the same point in
# the world, are the openings the same size, do the rooms stand next to each
# other instead of inside each other, is a doorway a CSG hole, and is the whole
# level one Ctrl-Z. That invariant is what the room generator will stand on,
# so it is a test and not a screenshot. Headless: it drives tools/modeling_shot
# in --serve mode, so it needs no screen.
if [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_check timeout 300 \
        python3 tools/innen_check.py --binary build/modeling_shot --port 8397
else
    absent innen_check
fi

# INNEN - the ROOM GENERATOR. Grows a floor from the phone box over the bridge
# and then asks the document what stands there: same seed same floor, no room
# inside another, every door docking with opposite normals, every room
# reachable from the start, zones rising by one per door, and the whole floor
# one Ctrl-Z. This is the test that lets the game have more than three rooms.
if [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_gen timeout 500 \
        python3 tools/innen_gen.py --binary build/modeling_shot --port 8398
else
    absent innen_gen
fi

# INNEN - das Gehaeuse: the rules of GDD 5.2 (warm rooms, the rebuild dice, the
# reaction to pingpong) measured in the SHIPPED runtime. The behaviour walks
# the generated floor's own graph a few thousand times at startup and prints
# what the rules did; the checker reads the distribution. Rules like these look
# right in a play session and are wrong by a third in the numbers.
if [ -x build/daidalos_runtime ] && [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_haus timeout 700 \
        python3 tools/innen_haus.py --port 8395
else
    absent innen_haus
fi

# INNEN - Licht & Puls: GDD 5.4, measured in the SHIPPED runtime. The house
# breathes on a 4-7 minute cycle, goes dark for 40-90 s and flickers for 5 s
# first. Nobody can check three numbers like that by playing - it would take
# forty seven-minute cycles with a stopwatch - so the behaviour runs its own
# clock at speed and prints the min/max of every phase it completed.
if [ -x build/daidalos_runtime ] && [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_puls timeout 700 \
        python3 tools/innen_puls.py --port 8391
else
    absent innen_puls
fi

# INNEN - Anker: GDD 5.3 and the inventory of 5.9. Five real objects, two
# jacket pockets each, and the promise the whole mechanic rests on - a room
# with one lying in it is never rebuilt again. The anchor list is one
# behaviour's idea and the rebuild dice are another's, so the day they stop
# agreeing nothing would look wrong. This walks a few thousand moves with a
# room anchored for the first half and released for the second.
if [ -x build/daidalos_runtime ] && [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_anker timeout 700 \
        python3 tools/innen_anker.py --port 8393
else
    absent innen_anker
fi

# ...and that floor photographed: a plan view framed around whatever the seed
# built, plus two from eye height inside it.
if [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders picture innen_gen_shot innen_gen_shot "$SHOTS/2[7-9]-innen-gen-*.png" \
        timeout 400 python3 tools/innen_gen_shot.py --seed 7 --port 8399 --out "$SHOTS"
else
    absent innen_gen_shot
fi

# ...and the same three rooms photographed from eye height, in two sizes. The
# pictures come out of the bridge, from examples/scripts/innen_m0.js, so a
# level that changes changes them - which is the point of having them in git.
if [ -x build/modeling_shot ]; then
    for SET in 1600x900: 1100x700:narrow-; do
        DIM=${SET%%:*}; TAG=${SET#*:}
        SW=${DIM%%x*}; SH=${DIM##*x}
        picture "innen_shots ${TAG:-plain}" "innen_shots(${SW}x${SH})" "$SHOTS/${TAG}2[0-3]-innen-*.png ${SW}x${SH}" \
                timeout 600 ./tools/innen_shots.sh "$SHOTS" "$SW" "$SH" "$TAG"
    done
else
    absent innen_shots
fi

# The player, WALKED - in the shipped runtime, headless, with no window and no
# keyboard: the level is built over the bridge, the player is switched to
# autoWalk, and build/daidalos_runtime is asked to simulate it while a probe
# behaviour prints where the capsule is. It is the only test in this suite that
# proves BEHAVIOURS RUN IN THE EXPORT - which they did not until the runtime
# learned the object model, the component table and the play bindings.
#
# The runtime template is not built by build.sh (it links what build.sh made),
# so it is built here if it is missing.
if [ -x build/daidalos_runtime ] && [ -x build/modeling_shot ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite innen_walk timeout 600 \
        python3 tools/innen_walk.py --seconds 18 --port 8394
else
    absent innen_walk
fi
