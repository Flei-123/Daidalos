# Short suites without ports or a screen.

# The release path (tools/release): one version number, the package's manifest
# against its bytes, the download host script. No build needed.
if have_python; then
    STRICT=0 passed_suite test_release timeout 300 python3 tests/test_release.py
else
    absent test_release
fi

# ODD JOBS - job 1, the Eiffel Tower, played by its own autoplay in the shipped
# runtime: two identical 900 s runs, the self tests, and a save that loads back.
if [ -x build/daidalos_runtime ] && have_python; then
    DAI_SHADER_DIR=shaders checks_suite oddjobs_check timeout 1200 python3 tools/oddjobs_check.py
else
    absent oddjobs_check
fi
