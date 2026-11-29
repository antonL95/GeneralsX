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
    printf 'PASS threat admission admits the weak target and holds the strong one (%s)\n' "$phase"
}
