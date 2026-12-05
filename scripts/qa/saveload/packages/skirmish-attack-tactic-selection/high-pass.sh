prepare() {
    grep -Fq ' create Player_1 TacticSelectionFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 TacticSelectionFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" -v own_build_draw_frame=124 '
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
            tactic = $7
            count = split($5, entries, ",")
            if ($2 != own_build_draw_frame || $5 != "SimpleAttack,SimpleAttack,FormationAttack,FormationAttack,FeintAttack" ||
                $6 < 0 || $6 >= count || entries[$6 + 1] != $7)
                bad = $0
        }
        $1 == "AI_TACTIC_REQUEST" && $3 == 4 && $4 == farm && $2 < 200 {
            if ($2 != own_build_draw_frame || $5 != tactic) {
                badRequest = $0
            } else if ($6 == 0 && ((tactic == "SimpleAttack" && $7 >= 3 && $7 <= 5 && $8 == 0) ||
                (tactic == "FormationAttack" && $7 == 2 && $8 == 6) || (tactic == "FeintAttack" && $7 == 3 && $8 == 6))) {
                first++
            } else if (tactic == "FeintAttack" && $6 == 1 && $7 == 1 && $8 == 2) {
                second++
            } else {
                badRequest = $0
            }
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
            if (first != expected || second != (expected && tactic == "FeintAttack") || badRequest) {
                printf "Incorrect %s dispatch: found requests %d/%d (%s) %s\n", tactic, first, second, phase, badRequest
                exit 1
            }
            printf "PASS tactic selection draws=%d (%s)\n", selections, phase
        }
    ' "$out/continue.log" "$log"
}
