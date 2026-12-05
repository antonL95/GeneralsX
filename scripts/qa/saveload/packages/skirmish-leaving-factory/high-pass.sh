prepare() {
    grep -Fq ' create PlyrCivilian FactoryExitFlag ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=1' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create PlyrCivilian FactoryExitFlag ' "$out/commands.txt" || return 0
    failed=0
    expect 'TEST skirmish-roam frame=200 advancing=0' || failed=1
    expect 'TEST skirmish-roam frame=201 advancing=1' || failed=1
    expect 'PKG67 power 270 FactoryExitTestCaster FactoryExitTestPower rank=1 ready=1' || failed=1
    expect 'PKG67 power 271 FactoryExitTestCaster FactoryExitTestPower rank=1 ready=0' || failed=1
    awk -F '\t' '
        FNR == NR && /^TEST frame 210: create / {
            split($0, words, " ")
            split(words[8], id, "=")
            if (words[5] == "MordorFighterHorde") eligible = id[2]
            if (words[5] == "FactoryExitFlag") flag = id[2]
        }
        FNR == NR { next }
        $1 == "AI_FLAG_CAPTURE" && $3 == 4 && $5 == flag && !squad { squad = $9 }
        END {
            if (!eligible || squad != eligible) {
                print "Expected flag recruit " eligible ", got " squad
                exit 1
            }
        }
    ' "$out/continue.log" "$log" || failed=1
    [ "$failed" -eq 0 ] || return 1
    printf 'PASS factory-exit status blocks flag recruitment, roaming defense and AI power readiness (%s)\n' "$phase"
}
