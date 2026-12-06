check() {
    awk -v first="$first" -v end="$end" '
        /^TEST object / && /MordorBarracks/ {
            frame = 0
            hp = -1
            for (i = 1; i <= NF; ++i) {
                if ($i ~ /^frame=/) { split($i, a, "="); frame = a[2] + 0 }
                if ($i ~ /^hp=/) { split($i, a, "="); hp = a[2] + 0 }
            }
            if (frame == 244) hp244 = hp
            if (frame == 310) hp310 = hp
        }
        END {
            if (first <= 244 && end >= 310) {
                if (hp244 < 0 || hp310 < 0) {
                    print "Missing MordorBarracks log samples" > "/dev/stderr"
                    exit 1
                }
                if (hp310 >= hp244) {
                    print "Expected GondorSentryTower to keep dealing damage across model condition changes: hp244=" hp244 " hp310=" hp310 > "/dev/stderr"
                    exit 1
                }
            }
        }
    ' "$log"
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '
            /^TEST object / && (/GondorSentryTower/ || /MordorBarracks/) {
                for (i = 1; i <= NF; ++i) {
                    if ($i ~ /^frame=/) {
                        split($i, a, "=")
                        if (a[2] + 0 >= first) print
                    }
                }
            }
        ' "$out/$phase.log" > "$out/barrel-count-transition-$phase.txt"
    done
    diff -u "$out/barrel-count-transition-continue.txt" "$out/barrel-count-transition-resume.txt"
}
