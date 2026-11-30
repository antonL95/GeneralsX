check() {
    if covers 609; then
        awk '
            $1 == "TEST" && $2 == "group-route" && $3 == "attack-state" && $4 == "frame=609" {
                n++
                if ($6 != "along=0.0" || $7 != "lateral=0.0") slotted++
                if ($8 != "attackmove=1" && $5 !~ /^object=GroupRouteKnight:/) {
                    printf "group-route-rows: %s %s, expected an attack move\n", $5, $8
                    bad = 1
                }
            }
            END { if (n != 4 || slotted < 3 || bad) { printf "group-route-rows: %d attack movers, %d in column slots\n", n, slotted; exit 1 } }
        ' "$log" || return 1
    fi
    if covers 1000; then
        awk '
            $1 == "TEST" && $2 == "group-route" && $3 == "health" && $4 == "frame=1000" {
                n++
                split($6, health, "="); split($7, most, "=")
                if (health[2] + 0 >= most[2] + 0) { printf "group-route-rows: bait health %s of %s, expected the attack move to fight\n", health[2], most[2]; bad = 1 }
            }
            END { if (n != 1 || bad) exit 1 }
        ' "$log" || return 1
    fi
    if covers 1020; then
        awk '
            $1 == "TEST" && $2 == "group-route" && $3 == "heading" && $4 == "frame=1020" {
                n++
                split($9, heading, "=")
                angle = heading[2] < 0 ? -heading[2] : heading[2]
                if (($7 == "along=0.0" && $8 == "lateral=0.0") || angle < 60 || angle > 120) {
                    printf "group-route-rows: %s %s heading %s, expected a column heading along the first leg, at least 60 degrees off the straight line\n", $5, $6, heading[2]
                    bad = 1
                }
            }
            END { if (n != 2 || bad) { printf "group-route-rows: %d route headings\n", n; exit 1 } }
        ' "$log" || return 1
    fi
    if covers 1028; then
        awk '
            $1 == "TEST" && $2 == "group-route" && $3 == "team-follow" && $4 == "frame=1026" { follow = $5 }
            $1 == "TEST" && $2 == "group-route" && $3 == "follow-offset" && $4 == "frame=1028" {
                n++
                split($7, offset, "=")
                if ($5 == "object=GroupRouteFollower:2") far = offset[2]
                if ($6 != "tagged=0") bad = 1
            }
            END {
                if (follow != "units=3" || n != 2 || bad || far == "" || far + 0 > 160 || far + 0 < 130) {
                    printf "group-route-rows: team follow %s, %d offsets, far member offset %s, expected 150\n", follow, n, far
                    exit 1
                }
            }
        ' "$log" || return 1
    fi
}
