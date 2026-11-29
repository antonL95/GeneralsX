check() {
    for frame in 310 600; do
        if covers "$frame"; then
            [ "$(grep -c "^TEST skirmish-threat-admit frame=$frame " "$log")" -eq 2 ] || {
                printf 'Expected two threat admission probes at frame %s (%s)\n' "$frame" "$phase" >&2
                return 1
            }
            grep "^TEST skirmish-threat-admit frame=$frame " "$log" | sed -n 1p | grep -q ' admitted=1 site=0 ' || {
                printf 'Weak target was not admitted at frame %s (%s)\n' "$frame" "$phase" >&2
                grep "^TEST skirmish-threat-admit frame=$frame " "$log" >&2
                return 1
            }
            grep "^TEST skirmish-threat-admit frame=$frame " "$log" | sed -n 2p | grep -q ' admitted=0 site=0 ' || {
                printf 'Strong target was not held back at frame %s (%s)\n' "$frame" "$phase" >&2
                grep "^TEST skirmish-threat-admit frame=$frame " "$log" >&2
                return 1
            }
        fi
    done
    if covers 330; then
        grep "^TEST skirmish-threat-scan frame=3[23]0 " "$log" | awk -F"total=" '
            NF == 2 { value[++n] = $2 + 0 }
            END { exit !(n == 3 && value[1] == value[2] && value[3] > value[1]) }
        ' || {
            printf "Expected the shared scan to keep its first point within a retail frame and rescan later (%s)\n" "$phase" >&2
            grep "^TEST skirmish-threat-scan " "$log" >&2
            return 1
        }
    fi
    printf 'PASS threat admission admits the weak target and holds the strong one (%s)\n' "$phase"
}
