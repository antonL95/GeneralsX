check() {
    covers 249 || return 0
    awk '
        $1 == "TEST" && $2 == "map-unit-ops" && $3 == "health-kind" && $4 == "frame=249" {
            if ($5 == "object=TeamHealthKindPlain") { plain = 1; if ($6 != "full=1" || $7 != "empty=0") bad = 1 }
            if ($5 == "object=TeamHealthKindRebuildHole") { hole = 1; if ($6 != "full=1" || $7 != "empty=0") bad = 1 }
            if ($5 == "object=TeamHealthKindInert") { inert = 1; if ($6 != "full=0" || $7 != "empty=1") bad = 1 }
        }
        END {
            if (!plain || !hole || !inert || bad) {
                printf "team-health-kinds failed: plain=%d hole=%d inert=%d bad=%d\n", plain, hole, inert, bad
                exit 1
            }
        }
    ' "$log"
}
