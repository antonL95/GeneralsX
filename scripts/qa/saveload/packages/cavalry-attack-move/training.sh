prepare() {
    for frame in 609 615 660 960; do
        printf '%s group-route-attack-state Player_1 GondorKnightHorde 0\n' "$frame"
        printf '%s group-route-attack-state Player_1 GondorKnightHorde 1\n' "$frame"
        printf '%s group-route-attack-state Player_1 GondorFighterHorde 0\n' "$frame"
    done
}

check() {
    covers 960 || return 0
    awk '
        $1 == "TEST" && $3 == "attack-state" {
            split($5, o, "="); split($11, x, "=")
            if ($4 == "frame=609") start[o[2]] = x[2]
            if ($4 == "frame=615" && $8 == "attackmove=1") held++
            if ($4 == "frame=960") { moved = x[2] - start[o[2]]; printf "TEST cavalry-attack-move %s advanced=%.0f\n", o[2], moved; if ($8 == "attackmove=1") kept++; if (o[2] ~ /Knight/ ? moved < 300 : moved <= 0) short++ }
        }
        END {
            printf "TEST cavalry-attack-move held=%d kept=%d short=%d\n", held, kept, short
            exit !(held == 3 && kept == 3 && short == 0)
        }
    ' "$log"
}
