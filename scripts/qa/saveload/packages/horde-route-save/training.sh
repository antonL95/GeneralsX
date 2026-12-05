check() {
    [ "$phase" = continue ] || return 0
    covers 300 || return 0
    awk -v save="$save_frame" '
        $1 == "TEST" && $2 == "path-member-routes" {
            routes = 0
            for (i = 4; i <= NF; i++)
                if ($i ~ /^routes=/) routes = substr($i, 8) + 0
            samples++
            if (routes > 0) { routed++; if (!first) first = $3 }
            if ($3 == save) atSave = routes
        }
        END {
            printf "horde-route-save samples=%d routed=%d firstRoute=%d routesAtSave=%d save=%d\n", samples, routed, first, atSave, save
            exit !(samples == 36 && routed > 0 && atSave > 0)
        }
    ' "$log"
}

compare() {
    awk -v save="$save_frame" '
        $1 == "TEST" && $2 == "path-member-routes" && $3 >= save {
            key = $3
            if (FILENAME == ARGV[1]) baseline[key] = $0
            else if ($0 == baseline[key]) delete baseline[key]
            else {
                printf "horde-route-save member routes differ after reload at frame %d\n", $3
                failed = 1
            }
        }
        END { exit (failed || length(baseline)) ? 1 : 0 }
    ' "$out/continue.log" "$out/resume.log"
}
