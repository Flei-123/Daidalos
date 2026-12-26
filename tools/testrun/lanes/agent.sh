# The agent tool, end to end: a game built from nothing through the CLI and the
# MCP server, stepped, rendered, replayed and exported. With it the generated
# API description is compared against the command registry.
agent_with_actions() {
    DAI_SHADER_DIR="$PWD/shaders" LANE_RESULT="$LANE_RESULT" timeout 3600 python3 "$TESTRUN/timed_agent.py" 2>&1 &&
    python3 tools/check_actions.py 2>&1
}

if [ -x build/dai ] && have_python; then
    STRICT=1 passed_suite test_agent agent_with_actions
else
    absent test_agent
fi
