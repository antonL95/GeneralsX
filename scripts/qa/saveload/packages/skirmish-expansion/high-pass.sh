prepare() {
    if grep -q ' create Player_2 SkirmishExpansionPorter ' "$out/commands.txt"; then
        cat <<'ENV' >> "$out/start.env"
GENERALSX_RETAIL_SKIRMISH_AI=brutal
GENERALSX_SKIRMISH_AI_TRACE=1
GENERALSX_TEST_SETUP+=slot0.template=-2
GENERALSX_TEST_SETUP+=slot0.original-template=-2
GENERALSX_TEST_END_GAME_TIMER+=quiet
ENV
        cat <<'ENV' >> "$out/resume.env"
GENERALSX_TEST_END_GAME_TIMER+=quiet
ENV
    fi
}

check() {
    if ! grep -q ' create Player_2 SkirmishExpansionPorter ' "$out/continue.txt"; then
        return 0
    fi
    if covers 50; then
        expect 'TEST skirmish-expansion frame=50 building=0 at-start=0' || return 1
    fi
    for frame in 132 300; do
        if covers "$frame"; then
            expect "TEST skirmish-expansion frame=$frame building=1 at-start=1" || return 1
        fi
    done
    printf 'PASS expansion tactic builds fortress at unoccupied player start across reload (%s)\n' "$phase"
}
