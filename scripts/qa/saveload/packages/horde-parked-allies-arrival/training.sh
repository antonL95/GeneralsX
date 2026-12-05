check() {
    [ "$phase" = continue ] || return 0
    covers 700 || return 0
    awk '
        $1 == "TEST" && $2 == "pos" && $3 == 700 && $5 == 0 {
            anchors++
            if ($10 == 1) { moving++; late = late " " $4 }
        }
        END {
            printf "horde-parked-allies-arrival anchors=%d movingAt700=%d [%s]\n", anchors, moving, late
            exit !(anchors == 6 && !moving)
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
                printf "horde-parked-allies-arrival position differs after reload at frame %d\n", $3
                failed = 1
            }
        }
        END { exit (failed || length(baseline)) ? 1 : 0 }
    ' "$out/continue.log" "$out/resume.log"
}
