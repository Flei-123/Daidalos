# Whatever sends rays once more, on a software driver that has ray units. In the lane
# `units` the driver of the machine usually has none and the shaders walk the tree.
if ray_driver=$(bash tools/ray_driver.sh); then
    eval "$ray_driver"
    export DAI_SHADER_DIR=shaders
    STRICT=1 passed_suite "rays, units" timeout 900 build/test_rays
    STRICT=1 passed_suite "area_lamps, units" timeout 900 build/test_area_lamps
    checks_suite "bounce, units" timeout 900 build/test_bounce
    checks_suite "effects, units" timeout 900 build/test_effects
else
    red ray_driver
fi
