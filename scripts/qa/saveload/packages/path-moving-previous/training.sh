check() {
    covers 250 || return 0
    awk -v phase="$phase" '
        BEGIN {
            want["shared"] = "0 0 61"; want["new"] = "1 14 61"
            want["shared-none"] = "1 14 61"; want["resumed"] = "0 0 59"
        }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($7, moving, "="); split($11, cost, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = moving[2] " " cost[2] " " cell[1]
            if (!(name in want) || from[2] != "60,280" || cell[2] != 280 || got != want[name]) {
                printf "path-moving-previous %s: moving, cost and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 4 : 1
            if (seen != expected) { printf "path-moving-previous: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
