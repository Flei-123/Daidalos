# The last third of the agent's checks: lane agent has the first, agent_more the second.
agent_rest() {
    DAI_SHADER_DIR="$PWD/shaders" LANE_RESULT="$LANE_RESULT" timeout 3600 python3 "$TESTRUN/timed_agent.py" 3/3 2>&1
}

if [ -x build/dai ] && have_python; then
    STRICT=1 passed_suite "test_agent, rest" agent_rest
else
    absent test_agent
fi
