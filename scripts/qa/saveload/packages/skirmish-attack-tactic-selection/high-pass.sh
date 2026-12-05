prepare() {
    grep -Fq ' create Player_1 TacticSelectionFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 TacticSelectionFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" '
        FNR == NR && /^TEST frame 45: create TacticSelectionFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR { next }
        /^TEST skirmish-probe frame=62 reachable=0$/ { unreachable++ }
        /^TEST skirmish-probe frame=122 reachable=1$/ { reachable++ }
        $1 == "AI_TACTIC_INELIGIBLE" && $2 == 64 && $3 == 4 && $4 == farm && $5 == 1 && $6 == 0 { rejected++ }
        $3 == 4 && $4 == farm && $2 >= 124 && $2 < 200 &&
            ($1 == "AI_TEAM_HOLD" || ($1 == "AI_THREAT_ADMIT" && $5 == 0)) { holds++ }
        $1 == "AI_TACTIC_SELECT" && $3 == 4 && $4 == farm && $2 < 200 {
            selections++
            count = split($5, entries, ",")
            if ($2 != 124 || $5 != "SimpleAttack,SimpleAttack,FormationAttack,FormationAttack,FeintAttack" ||
                $6 < 0 || $6 >= count || entries[$6 + 1] != $7)
                bad = $0
        }
        $1 == "AI_TACTIC_REQUEST" && $3 == 4 && $4 == farm && $2 < 200 {
            requests++
            if ($2 != 124 || $5 != "FormationAttack" || $6 != 0 || $7 != 2 || $8 != 6)
                badRequest = $0
        }
        END {
            if (phase == "continue" && (unreachable != 3 || reachable != 1 || !holds)) {
                printf "Expected 3 unreachable routes, 1 reachable route and a held request, saw %d/%d/%d\n", unreachable, reachable, holds
                exit 1
            }
            expected = phase == "continue" ? 1 : 0
            if (selections != expected || rejected != expected || bad) {
                printf "Expected %d draw and %d rejection for farm %s, saw %d and %d (%s) %s\n", expected, expected, farm, selections, rejected, phase, bad
                exit 1
            }
            if (requests != expected || badRequest) {
                printf "Expected %d FormationAttack 2..6 request, saw %d (%s) %s\n", expected, requests, phase, badRequest
                exit 1
            }
            printf "PASS tactic selection draws=%d (%s)\n", selections, phase
        }
    ' "$out/continue.log" "$log"
}
