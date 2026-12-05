check() {
    covers 250 || return 0
    awk -v first="$first" '
        BEGIN {
            want["knights"] = "1 0 14"
            want["guards"] = "0 0 0"
        }
        $1 == "TEST" && $2 == "path-neighbour" && ($4 ~ /^(knights|guards)-/) {
            split($4, name, "-")
            delete field
            for (i = 5; i <= NF; i++) { split($i, kv, "="); field[kv[1]] = kv[2] }
            seen[name[1]]++
            got = field["moving"] " " (("mate" in field) ? field["mate"] : 0) " " field["cost"]
            if (got != want[name[1]]) {
                printf "path-horde-mate %s: moving, mate and cost %s, wanted %s\n", $4, got, want[name[1]]
                bad = 1
            }
        }
        END {
            if (first <= 250 && seen["knights"] != 3) { printf "path-horde-mate: %d knights probes, wanted 3\n", seen["knights"]; bad = 1 }
            if (seen["guards"] != 3) { printf "path-horde-mate: %d guards probes, wanted 3\n", seen["guards"]; bad = 1 }
            exit bad
        }
    ' "$log" || return 1
    printf 'PASS a moving horde mate costs a neighbour cell like any moving ally (%s)\n' "$phase"
}
