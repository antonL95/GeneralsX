check() {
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
}
