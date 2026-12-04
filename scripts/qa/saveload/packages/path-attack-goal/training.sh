check() {
    covers 246 || return 0
    awk -v phase="$phase" '
        BEGIN { want["foot-attack"] = "1 30 61"; want["foot-move"] = "1 0 61"; want["vehicle-attack"] = "1 30 61"; want["resumed-attack"] = "1 30 59" }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($9, goal, "="); split($11, cost, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = goal[2] " " cost[2] " " cell[1]
            if (!(name in want) || from[2] != "60,310" || cell[2] != 310 || got != want[name]) {
                printf "path-attack-goal %s: goal, cost and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 4 : 1
            if (seen != expected) { printf "path-attack-goal: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
