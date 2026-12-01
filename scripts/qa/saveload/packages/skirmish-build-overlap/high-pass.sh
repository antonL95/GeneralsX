prepare() {
    if ! grep -q '^3 pkg23-set-cash Player_2 - 0 6000$' "$out/commands.txt"; then
        return
    fi
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
    awk -v end="$end" 'BEGIN {
        for (frame = 120; frame <= end; frame += 60)
            print frame, "footprint-overlap Player_2 - 0"
    }'
}

check() {
    if ! grep -q '^3 pkg23-set-cash Player_2 - 0 6000$' "$out/continue.txt"; then
        return 0
    fi
    grep '^TEST footprint-pair ' "$log" | head -8
    awk -v end="$end" '$1 == "TEST" && $2 ~ /^footprint-overlap/ {
        split($3, f, "="); split($4, s, "="); split($5, p, "=")
        scans++
        if (p[2] + 0 > 0) bad++
        if (s[2] + 0 > most) most = s[2] + 0
    }
    END {
        print "Footprint scans", scans, "with overlap", bad + 0, "most structures", most
        exit !(scans > 0 && bad == 0)
    }' "$log" || return 1
}
