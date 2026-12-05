check() {
    [ "$phase" = continue ] || return 0
    covers 700 || return 0
    awk '
        $1 == "TEST" && $2 == "pos" && $3 <= 700 {
            id = $4
            if ($5 == 0) {
                if ($3 == 700) { anchors++; if ($10 == 1) { moving++; late = late " " id } }
                next
            }
            dx = $6 - px[id]; dy = $7 - py[id]
            sx = $6 - $11; sy = $7 - $12
            if ((id in px) && dx * dx + dy * dy < 0.0001 && $9 > 0.05 && sx * sx + sy * sy > 25) {
                if (++still[id] == 60) { frozen++; stuck = stuck " " id "@" $3 }
            } else
                still[id] = 0
            px[id] = $6; py[id] = $7
        }
        END {
            printf "horde-parked-allies anchors=%d movingAt700=%d [%s] frozen=%d [%s]\n", anchors, moving, late, frozen, stuck
            exit !(anchors == 6 && !moving && !frozen)
        }
    ' "$log"
}

compare() {
    awk -v save="$save_frame" '
        $1 == "TEST" && $2 == "pos" && $3 >= save {
            key = $3 " " $4
            if (FILENAME == ARGV[1]) baseline[key] = $0
            else if ($0 == baseline[key]) delete baseline[key]
            else {
                printf "horde-parked-allies position differs after reload at frame %d\n", $3
                failed = 1
            }
        }
        END { exit (failed || length(baseline)) ? 1 : 0 }
    ' "$out/continue.log" "$out/resume.log"
}
