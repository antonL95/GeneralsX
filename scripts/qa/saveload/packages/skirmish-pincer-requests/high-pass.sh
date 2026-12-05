prepare() {
    grep -Fq ' create Player_1 PincerRequestsFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 PincerRequestsFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" '
        FNR == NR && /^TEST frame 45: create PincerRequestsFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR { next }
        $1 == "AI_TACTIC_SELECT" && $2 == 304 && $3 == 4 && $4 == farm && $7 == "PincerAttack" {
            draws++
        }
        $1 == "AI_TACTIC_REQUEST" && $2 == 304 && $3 == 4 && $4 == farm {
            if ($5 == "PincerAttack" && $7 == 2 && $8 == 4) requests[$6]++
            else bad++
        }
        $1 == "AI_THREAT_ADMIT" && $2 == 304 && $3 == 4 && $4 == farm && $5 == 0 && $7 == 3 { firstHeld++ }
        $1 == "AI_TEAM_HOLD" && $2 == 304 && $3 == 4 && $4 == farm && $5 == 0 && $6 == 2 { secondHeld++ }
        END {
            expected = phase == "continue" ? 1 : 0
            if (draws != expected || requests[0] != expected || requests[1] != expected ||
                firstHeld != expected || secondHeld != expected || bad) {
                printf "Expected %d Pincer selection and two 2..4 requests, saw %d selection, %d/%d requests (%s)\n", expected, draws, requests[0], requests[1], phase
                printf "Expected separate holds for a three-member team and an empty team, saw %d/%d\n", firstHeld, secondHeld
                exit 1
            }
            printf "PASS PincerAttack dispatch (%s)\n", phase
        }
    ' "$out/continue.log" "$log"
}
