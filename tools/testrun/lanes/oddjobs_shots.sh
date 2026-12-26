# The seven states of job 1, photographed at 1280x720 and 1920x1080. Its long part
# is the autoplay bake (build/oddjobs_bakes), which nothing else reads or writes.
if [ -x build/daidalos_runtime ] && have_python; then
    mkdir -p "$SHOTS"
    SUITE_NOTE="ok  ($SHOTS/oj-0[0-7]-*.png, wide-oj-*)" DAI_SHADER_DIR=shaders \
        checks_suite oddjobs_shots timeout 2400 python3 tools/oddjobs_shots.py --out "$SHOTS"
else
    absent oddjobs_shots
fi
