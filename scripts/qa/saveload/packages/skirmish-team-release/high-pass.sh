prepare() {
    if grep -q '^45 create Player_1 GondorFarm 0 2180,3050,0$' "$out/commands.txt"; then
        printf '%s\n' 'set environment GENERALSX_RETAIL_SKIRMISH_AI brutal' 'set environment GENERALSX_SKIRMISH_AI_TRACE 1' >> "$out/start.gdb"
        printf '%s\n' 'set environment GENERALSX_SKIRMISH_AI_TRACE 1' >> "$out/resume.gdb"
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
        $1 == "AI_TEAM_HOLD" && $3 == 4 && $4 == farm {
            held++
            if ($6 < 3 || $6 > 5 || $5 >= $6) bad = "hold outside the drawn minimum: " $0
            if (minimum && $6 != minimum) bad = "request minimum redrawn: " $0
            minimum = $6
        }
        $1 == "AI_WAVE" && $3 == 4 && $4 == "structure" && $6 == farm {
            waves++
            if ($5 < 3 || (minimum && $5 < minimum)) bad = "wave below the request minimum: " $0
        }
        END {
            if (bad) { print bad " (" phase ")"; exit 1 }
            if (!held && !waves) { print "No structure team request for farm " farm " (" phase ")"; exit 1 }
            printf "PASS structure team held=%d minimum=%d waves=%d (%s)\n", held, minimum, waves, phase
        }
    ' "$out/continue.log" "$log"
}
