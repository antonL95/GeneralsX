check() {
    covers 246 || return 0
    awk -v phase="$phase" '
        BEGIN { want["standing"] = "1 1 61"; want["walking"] = "0 0 61"; want["resumed"] = "1 1 59" }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($6, allies, "="); split($9, goal, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = goal[2] " " allies[2] " " cell[1]
            if (!(name in want) || from[2] != "60,300" || cell[2] != 300 || got != want[name]) {
                printf "path-goal-owner %s: goal, allies and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 3 : 1
            if (seen != expected) { printf "path-goal-owner: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
