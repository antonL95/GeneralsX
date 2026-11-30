prepare() {
    frame=480
    while [ "$frame" -le 1200 ] && [ "$frame" -le "$end" ]; do
        printf '%s probe-world Player_1 GondorKnightsofDol 0\n' "$frame"
        printf '%s probe-world Player_1 GondorKnightsofDolHorde 0\n' "$frame"
        frame=$((frame + 6))
    done
}

check() {
    covers 1200 || return 0
    awk -F'\t' '
        $1 == "PROBE" && ($4 == "GondorKnightsofDol" || $4 == "GondorKnightsofDolHorde") {
            key = $2 SUBSEP $4
            count[key]++
            split($6, p, "[=,]")
            if (p[1] != "pos" || $7 !~ /^heading=-?[0-9]/ || $8 !~ /^health=[0-9]/) bad++
            if ($2 == 480 && $4 == "GondorKnightsofDol") first[$3] = p[2] "," p[3]
            if ($2 == 1200 && $4 == "GondorKnightsofDol") { last[$3] = p[2] "," p[3]; riders++ }
        }
        END {
            for (id in last) if (id in first && first[id] != last[id]) moved++
            printf "probe-world riders=%d moved=%d bad=%d samples=%d\n", riders, moved, bad, length(count)
            exit !(riders == 10 && moved == 10 && bad == 0 && length(count) == 242)
        }
    ' "$log"
}
