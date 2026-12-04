check() {
    covers 246 || return 0
    awk -v phase="$phase" '
        BEGIN { want["shared"] = "0 61"; want["new"] = "1 61"; want["shared-none"] = "1 61"; want["resumed"] = "0 59" }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($5, passable, "="); split($10, enemy, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = enemy[2] " " cell[1]
            if (!(name in want) || passable[2] != 1 || from[2] != "60,290" || cell[2] != 290 || got != want[name]) {
                printf "path-enemy-previous %s: enemy and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 4 : 1
            if (seen != expected) { printf "path-enemy-previous: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
