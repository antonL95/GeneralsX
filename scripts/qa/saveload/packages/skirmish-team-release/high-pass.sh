prepare() {
    if grep -q '^45 create Player_1 GondorFarm 0 2180,3050,0$' "$out/commands.txt"; then
        printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
        printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
    fi
}

check() {
    grep -q '^45 create Player_1 GondorFarm 0 2180,3050,0$' "$out/continue.txt" || return 0
    [ "$phase" = continue ] || return 0
    awk -F '\t' -v phase="$phase" '
        FNR == NR && /^TEST frame 45: create GondorFarm for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            farm = id[2]
        }
        FNR == NR { next }
        $1 == "AI_TACTIC_SELECT" && $2 == 64 && $3 == 4 && $4 == farm { initialTactic = $7 }
        $1 == "AI_TACTIC_REQUEST" && $2 == 64 && $3 == 4 && $4 == farm && $5 == "FeintAttack" {
            if ($6 == 0 && $7 == 3 && $8 == 6) mainRequest++
            if ($6 == 1 && $7 == 1 && $8 == 2) flankRequest++
        }
        $1 == "AI_TEAM_HOLD" && $3 == 4 && $4 == farm {
            if (initialTactic == "FeintAttack") {
                if ($2 == 64 || $2 == 124) {
                    ++feintHold[$2, $6]
                    if ($5 >= $6) bad = "Feint recruited enough units for a held request: " $0
                }
                next
            }
            held++
            if ($6 < 3 || $6 > 5 || $5 >= $6) bad = "hold outside the drawn minimum: " $0
            if (minimum && $6 != minimum) bad = "request minimum redrawn: " $0
            minimum = $6
        }
        $1 == "AI_WAVE" && $3 == 4 && $4 == "structure" && $6 == farm {
            if (initialTactic == "FeintAttack" && $2 < 184) bad = "wave sent while both Feint requests were held: " $0
            if (initialTactic == "FeintAttack") next
            waves++
            if ($5 < 3 || (minimum && $5 < minimum)) bad = "wave below the request minimum: " $0
        }
        END {
            if (bad) { print bad " (" phase ")"; exit 1 }
            if (initialTactic == "FeintAttack") {
                if (mainRequest != 1 || flankRequest != 1 || feintHold[64, 3] != 1 || feintHold[64, 1] != 1 ||
                    feintHold[124, 3] != 1 || feintHold[124, 1] != 1) {
                    print "Feint did not hold both drawn request minima at frames 64 and 124 (" phase ")"
                    exit 1
                }
                printf "PASS both Feint requests retain their minimum while held (%s)\n", phase
                exit 0
            }
            if (!held && !waves) { print "No structure team request for farm " farm " (" phase ")"; exit 1 }
            printf "PASS structure team held=%d minimum=%d waves=%d (%s)\n", held, minimum, waves, phase
        }
    ' "$out/continue.log" "$log"
}
