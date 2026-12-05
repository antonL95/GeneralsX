prepare() {
    grep -Fq ' create Player_1 TacticHeroOvercapFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 TacticHeroOvercapFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" -v own_build_draw_frame=124 '
        FNR == NR && /^TEST frame 45: create TacticHeroOvercapFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR && $1 == "AI_TACTIC_SELECT" && $2 == own_build_draw_frame && $3 == 4 && $4 == farm {
            tactic = $7
            draws++
        }
        FNR == NR && $1 == "AI_TACTIC_REQUEST" && $2 == own_build_draw_frame && $3 == 4 && $4 == farm {
            if ($5 == tactic && $6 == 0 && ((tactic == "FormationAttack" && $7 == 2 && $8 == 6) ||
                (tactic == "FeintAttack" && $7 == 3 && $8 == 6))) first++
            else if ($5 == tactic && tactic == "FeintAttack" && $6 == 1 && $7 == 1 && $8 == 2) second++
            else badRequest++
        }
        FNR == NR { next }
        /^TEST frame 220: create MordorGothmog for Player_2 / {
            split($0, words, " ")
            split(words[8], id, "=")
            hero = id[2]
        }
        /^TEST frame 230: create MordorBatteringRam for Player_2 / {
            split($0, words, " ")
            split(words[8], id, "=")
            machines[id[2]] = 1
        }
        $1 == "AI_THREAT_ADMIT" && $2 > 230 && $3 == 4 && $4 == farm && $5 == 1 && $10 == 1 &&
            $7 == (tactic == "FeintAttack" ? 3 : 7) { full[$2]++ }
        $1 == "AI_TARGET" && $2 > 230 && $3 == 4 && $4 == "attack" && $6 == farm {
            if ($5 == hero) { heroOrders++; releaseFrame = $2 }
            else if (!seen[$2, $5]++) {
                ordinary[$2]++
                if ($5 in machines) machineOrders[$2]++
            }
        }
        END {
            cap = tactic == "FeintAttack" ? 2 : 6
            if (draws != 1 || first != 1 || second != (tactic == "FeintAttack") || badRequest ||
                !hero || heroOrders != 1 || full[releaseFrame] != 1 || ordinary[releaseFrame] != cap || machineOrders[releaseFrame] != 2) {
                printf "Expected %s to fill its cap %d then release one extra hero, saw full=%d hero=%d ordinary=%d machines=%d (%s)\n", tactic, cap, full[releaseFrame], heroOrders, ordinary[releaseFrame], machineOrders[releaseFrame], phase
                exit 1
            }
            printf "PASS %s recruits %d ordinary units and its over-cap hero (%s)\n", tactic, cap, phase
        }
    ' "$out/continue.log" "$log"
}
