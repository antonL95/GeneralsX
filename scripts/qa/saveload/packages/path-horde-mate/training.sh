check() {
    covers 250 || return 0
    awk '
        BEGIN { want["knights"] = "1 14"; want["guards"] = "0 0" }
        $1 == "TEST" && $2 == "path-neighbour" && $4 ~ /^(knights|guards)-/ {
            split($4, name, "-")
            delete field
            for (i = 5; i <= NF; i++) { split($i, kv, "="); field[kv[1]] = kv[2] }
            seen[name[1]]++
            got = field["moving"] " " field["cost"]
            if (field["mate"] != "" && field["mate"] != 0) got = got " mate=" field["mate"]
            if (got != want[name[1]]) {
                printf "path-horde-mate %s: moving and cost %s, wanted %s\n", $4, got, want[name[1]]
                bad = 1
            }
        }
        END {
            if (seen["knights"] != 1 || seen["guards"] != 3) {
                printf "path-horde-mate: %d knights and %d guards probes, wanted 1 and 3\n", seen["knights"], seen["guards"]
                bad = 1
            }
            exit bad
        }
    ' "$log" || return 1
    printf 'PASS a moving horde mate costs a neighbour cell like any moving ally (%s)\n' "$phase"
}
