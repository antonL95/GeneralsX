prepare() {
    probe=240
    while [ "$probe" -le 610 ] && [ "$probe" -le "$end" ]; do
        printf '%s horde-choke Player_1 HordeChokeRiderHorde 0\n' "$probe"
        printf '%s path-member-routes Player_1 HordeChokeRiderHorde 0\n' "$probe"
        probe=$((probe + 1))
    done
}

check() {
    [ "$phase" = continue ] || return 0
    covers 610 || return 0
    awk '
        $1 == "TEST" && $2 == "horde-choke" {
            samples++
            moving[$3] = $5
            if ($4 != 10) lost = 1
            if ($7 > throat) throat = $7
            if ($9 > penetration) { penetration = $9; overlapFrame = $3 }
            if ($3 == 610) { arrived = $8; error = $10; stopped = !$5; x = $12; y = $13 }
        }
        $1 == "TEST" && $2 == "path-member-routes" {
            routes = 0
            turns = 0
            for (i = 4; i <= NF; i++) {
                if ($i ~ /^routes=/) routes = substr($i, 8) + 0
                if ($i ~ /^turning=/) turns = substr($i, 9) + 0
            }
            if (routes > 0 && moving[$3]) { routed++; if (!firstRoute) firstRoute = $3 }
            if (turns > 0) { turning++; if (!firstTurn) firstTurn = $3 }
        }
        END {
            printf "horde-choke-riders samples=%d throat=%d penetration=%.4f frame=%d routed=%d firstRoute=%d turning=%d firstTurn=%d arrived=%d slotError=%.4f anchor=(%.2f,%.2f)\n", samples, throat, penetration, overlapFrame, routed, firstRoute, turning, firstTurn, arrived, error, x, y
            exit !(samples == 371 && !lost && throat > 0 && penetration <= 0.01 && routed > 0 && !turning && arrived == 10 && error <= 20 && stopped)
        }
    ' "$log"
}

compare() {
    awk -v save="$save_frame" '
        $1 == "TEST" && ($2 == "horde-choke" || $2 == "path-member-routes") && $3 >= save {
            key = $2 " " $3
            if (FILENAME == ARGV[1]) baseline[key] = $0
            else if ($0 == baseline[key]) delete baseline[key]
            else {
                printf "horde-choke-riders observation differs after reload at frame %d\n", $3
                failed = 1
            }
        }
        END { exit (failed || length(baseline)) ? 1 : 0 }
    ' "$out/continue.log" "$out/resume.log"
}
