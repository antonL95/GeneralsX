prepare() {
    grep -Fq ' create Player_1 PincerRequestsFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_1 PincerRequestsFarm ' "$out/commands.txt" || return 0
    awk -F '\t' -v phase="$phase" -v own_build_save_frame=325 '
        FNR == NR && /^TEST frame 45: create PincerRequestsFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR { next }
        $3 != 4 || $4 != farm || $2 >= own_build_save_frame { next }
        $1 == "AI_TACTIC_SELECT" && $7 == "PincerAttack" { draws[$2]++ }
        $1 == "AI_TACTIC_REQUEST" && $5 == "PincerAttack" {
            if (($6 == 0 || $6 == 1) && $7 == 2 && $8 == 4) requests[$2, $6]++
            else bad++
        }
        $1 == "AI_THREAT_ADMIT" && $5 == 0 && $7 == 3 { firstHeld[$2]++ }
        $1 == "AI_TEAM_HOLD" && $5 == 0 && $6 == 2 { secondHeld[$2]++ }
        END {
            for (frame in draws) {
                ++count
                if (draws[frame] != 1 || requests[frame, 0] != 1 || requests[frame, 1] != 1 ||
                    firstHeld[frame] != 1 || secondHeld[frame] != 1) {
                    printf "Pincer at frame %s needs two 2..4 requests and separate holds, saw requests %d/%d and holds %d/%d\n", frame, requests[frame, 0], requests[frame, 1], firstHeld[frame], secondHeld[frame]
                    bad++
                }
            }
            if ((phase == "continue" && !count) || (phase == "resume" && count) || bad) exit 1
            printf "PASS PincerAttack dispatch picks=%d (%s)\n", count, phase
        }
    ' "$out/continue.log" "$log"
}
