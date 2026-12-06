check() {
    awk -v first="$first" -v end="$end" '
        $1 == "TEST" && $2 == "health" && $5 == "MordorBarracks" {
            hp = -1
            for (i = 1; i <= NF; ++i) {
                if ($i ~ /^health=/) { split($i, a, "="); hp = a[2] + 0 }
            }
            if ($3 == 244) hp244 = hp
            if ($3 == 310) hp310 = hp
        }
        END {
            if (first <= 244 && end >= 310) {
                if (hp244 == "" || hp310 == "") {
                    print "Missing MordorBarracks health samples" > "/dev/stderr"
                    exit 1
                }
                if (hp310 >= hp244) {
                    print "Expected DwarvenSentryTower_Independent to keep dealing damage across model condition changes: hp244=" hp244 " hp310=" hp310 > "/dev/stderr"
                    exit 1
                }
            }
        }
    ' "$log"
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '
            /^TEST health / && (/DwarvenSentryTower_Independent/ || /MordorBarracks/) && $3 + 0 >= first { print }
            /^TEST frame [0-9]+: object / && (/DwarvenSentryTower_Independent/ || /MordorBarracks/) && substr($3, 1, length($3) - 1) + 0 >= first { print }
        ' "$out/$phase.log" > "$out/barrel-count-transition-$phase.txt"
    done
    diff -u "$out/barrel-count-transition-continue.txt" "$out/barrel-count-transition-resume.txt"
}
