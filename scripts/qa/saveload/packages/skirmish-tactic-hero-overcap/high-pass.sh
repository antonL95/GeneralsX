prepare() {
    grep -Fq ' create Player_1 TacticHeroOvercapFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 TacticHeroOvercapFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" '
        FNR == NR && /^TEST frame 45: create TacticHeroOvercapFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR && $1 == "AI_TACTIC_REQUEST" && $2 == 124 && $3 == 4 && $4 == farm &&
            $5 == "FormationAttack" && $8 == 6 { formation++ }
        FNR == NR { next }
        /^TEST frame 220: create MordorGothmog for Player_2 / {
            split($0, words, " ")
            split(words[8], id, "=")
            hero = id[2]
        }
        $1 == "AI_TARGET" && $2 == 244 && $3 == 4 && $4 == "attack" && $6 == farm {
            if ($5 == hero) heroOrders++
            else ordinaryOrders++
        }
        END {
            if (formation != 1 || !hero || heroOrders != 1 || ordinaryOrders != 6) {
                printf "Expected FormationAttack (6 ordinary plus hero), saw request=%d hero=%d ordinary=%d (%s)\n", formation, heroOrders, ordinaryOrders, phase
                exit 1
            }
            printf "PASS FormationAttack recruits six ordinary units and its over-cap hero (%s)\n", phase
        }
    ' "$out/continue.log" "$log"
}
