check() {
    covers 250 || return 0
    awk -v phase="$phase" '
        BEGIN {
            want["A"] = "0 61"; want["B"] = "1 61"; want["C"] = "1 59"; want["C2"] = "1 61"
            want["D-none"] = "1 61"; want["E"] = "0 61"; want["H"] = "0 61"
        }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($9, goal, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = goal[2] " " cell[1]
            if (!(name in want) || from[2] != "60,270" || cell[2] != 270 || got != want[name]) {
                printf "path-goal-previous %s: goal and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 7 : 1
            if (seen != expected) { printf "path-goal-previous: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
