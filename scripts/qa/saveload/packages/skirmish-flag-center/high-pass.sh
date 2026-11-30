prepare() {
    if grep -q ' create PlyrCivilian SkirmishFlagCenterTargetFlag ' "$out/commands.txt"; then
        printf '%s\n' 'set environment GENERALSX_RETAIL_SKIRMISH_AI brutal' 'set environment GENERALSX_SKIRMISH_AI_TRACE 1' >> "$out/start.gdb"
        printf '%s\n' 'set environment GENERALSX_SKIRMISH_AI_TRACE 1' >> "$out/resume.gdb"
    fi
}

check() {
    if ! grep -q ' create PlyrCivilian SkirmishFlagCenterTargetFlag ' "$out/continue.txt"; then
        return 0
    fi
    for frame in 200 201; do
        if covers "$frame"; then
            expect "TEST skirmish-capture frame=$frame index=0 active=1 target=1" || return 1
            expect "TEST skirmish-guard frame=$frame index=1 guarding=0" || return 1
        fi
    done
    if [ "$phase" = continue ]; then
        awk -F '\t' '
            /^TEST frame 46: create SkirmishFlagCenterEscortHorde / {
                split($0, words, " ")
                split(words[8], id, "=")
                escort[++escorts] = id[2]
            }
            /^TEST frame 100: create MordorFighterHorde for Player_2 / {
                split($0, words, " ")
                split(words[8], id, "=")
                capable = id[2]
            }
            $1 == "AI_FLAG_CAPTURE" && $3 == 4 && !squad { size = $7; squad = $9 }
            END {
                split(capable "," escort[2] "," escort[1], order, ",")
                expected = order[1]
                for (i = 2; i <= size; i++)
                    expected = expected "," order[i]
                if (!squad || squad != expected) {
                    print "Flag squad " squad " is not the unit registry prefix " expected
                    exit 1
                }
            }
        ' "$log" || return 1
    fi
    printf 'PASS flag squad chooses closest flag to squad center (%s)\n' "$phase"
}
