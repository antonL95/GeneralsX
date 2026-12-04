check() {
    covers 246 || return 0
    awk -v phase="$phase" '
        BEGIN { want["alive"] = "1 0 61"; want["lying"] = "1 0 61"; want["moved"] = "0 0 61"; want["enemy-moved"] = "0 0 61"; want["resumed"] = "0 0 59" }
        $1 == "TEST" && $2 == "path-neighbour" {
            seen++
            name = $4
            split($6, allies, "="); split($10, enemy, "="); split($12, from, "="); split($13, to, "=")
            split(to[2], cell, ",")
            got = allies[2] " " enemy[2] " " cell[1]
            if (!(name in want) || from[2] != "60,320" || cell[2] != 320 || got != want[name]) {
                printf "path-fallen %s: allies, enemy and column %s, wanted %s (from %s)\n", name, got, want[name], from[2]
                bad = 1
            }
        }
        END {
            expected = phase == "continue" ? 5 : 1
            if (seen != expected) { printf "path-fallen: %d probe lines, wanted %d\n", seen, expected; bad = 1 }
            exit bad
        }
    ' "$log"
}
