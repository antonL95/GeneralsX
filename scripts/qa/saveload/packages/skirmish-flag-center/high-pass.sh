prepare() {
    if grep -q ' create PlyrCivilian SkirmishFlagCenterTargetFlag ' "$out/commands.txt"; then
        printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
        printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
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
            /^TEST skirmish-idle frame=124 / {
                split($0, words, " ")
                split(words[4], id, "=")
                split(words[5], state, "=")
                idle[id[2]] = state[2] + 0
            }
            $1 == "AI_FLAG_CAPTURE" && $2 == 124 && $3 == 4 && !squad {
                size = $7; eligible = $8; squad = $9
            }
            END {
                count = 1
                order[1] = capable
                for (i = 2; i >= 1; i--)
                    if (idle[escort[i]]) order[++count] = escort[i]
                if (!capable || escorts != 2 || !(escort[1] in idle) || !(escort[2] in idle) ||
                    !squad || size < 1 || size > count || eligible != count) {
                    print "Flag squad or its eligible recruits were missing"
                    exit 1
                }
                expected = capable
                for (i = 2; i <= size; i++)
                    expected = expected "," order[i]
                if (squad != expected) {
                    print "Flag squad " squad " is not the eligible unit registry prefix " expected
                    exit 1
                }
            }
        ' "$log" || return 1
    fi
    printf 'PASS flag squad chooses closest flag to squad center (%s)\n' "$phase"
}
