prepare() {
    frame=480
    while [ "$frame" -le 1240 ] && [ "$frame" -le "$end" ]; do
        printf '%s probe-world Player_1 GondorKnightsofDol 0\n' "$frame"
        printf '%s probe-world Player_1 GondorKnightsofDolHorde 0\n' "$frame"
        frame=$((frame + 6))
    done
}

check() {
    covers 942 || return 0
    awk -F'\t' -v frames='792,942' -v anchor='GondorKnightsofDolHorde' -v member='GondorKnightsofDol' -v want='-4.1' -v spread='30' -v name='probe-horde-reversal' '
        BEGIN { n = split(frames, list, ","); for (i = 1; i <= n; i++) wanted[list[i]] = 1 }
        $1 == "PROBE" && ($2 in wanted) && ($4 == anchor || $4 == member) {
            split($6, p, "[=,]")
            split($7, h, "=")
            if ($4 == anchor) { ax[$2] = p[2]; ay[$2] = p[3]; ah[$2] = h[2] }
            else { k = ++count[$2]; mx[$2, k] = p[2]; my[$2, k] = p[3] }
        }
        END {
            bad = 0
            for (i = 1; i <= n; i++) {
                f = list[i]; sum = 0; lo = 1e9; hi = -1e9
                c = cos(ah[f]); s = sin(ah[f])
                for (k = 1; k <= count[f]; k++) {
                    v = (mx[f, k] - ax[f]) * c + (my[f, k] - ay[f]) * s
                    sum += v; if (v < lo) lo = v; if (v > hi) hi = v
                }
                mean = count[f] ? sum / count[f] : 1e9
                printf "TEST %s frame=%s members=%d mean_forward=%.1f spread=%.1f want=%s,%s\n", name, f, count[f], mean, hi - lo, want, spread
                if (count[f] == 0 || mean < want - 3 || mean > want + 3 || hi - lo < spread - 4 || hi - lo > spread + 4) bad++
            }
            exit bad != 0
        }
    ' "$log"
}
