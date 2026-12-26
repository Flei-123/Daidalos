# examples/whistle_peak: the playtest bot plays a whole chapter in first person,
# and reports it when a key thing is missing.
if [ -x build/dai ] && have_python; then
    DAI_SHADER_DIR=shaders passed_suite park_check timeout 3600 python3 tests/park_check.py
else
    absent park_check
fi
