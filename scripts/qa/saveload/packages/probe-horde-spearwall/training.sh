prepare() {
    frame=312
    while [ "$frame" -le 1362 ] && [ "$frame" -le "$end" ]; do
        printf '%s probe-world Player_1 GondorFountainGuard 0\n' "$frame"
        printf '%s probe-world Player_1 GondorFountainGuardHorde 0\n' "$frame"
        frame=$((frame + 6))
    done
}

check() {
    covers 1032 || return 0
    awk -F'\t' -v frames='636,1032' -v anchor='GondorFountainGuardHorde' -v member='GondorFountainGuard' -v want='1.4' -v spread='28' -v reach='150' -v name='probe-horde-spearwall' '
        BEGIN { n = split(frames, list, ","); for (i = 1; i <= n; i++) wanted[list[i]] = 1 }
        $1 == "PROBE" && ($2 in wanted) && ($4 == anchor || $4 == member) {
            split($6, p, "[=,]")
            split($7, h, "=")
            if ($4 == anchor) { ax[$2] = p[2]; ay[$2] = p[3]; ah[$2] = h[2] }
            else { k = ++seen[$2]; sx[$2, k] = p[2]; sy[$2, k] = p[3] }
        }
        END {
            bad = 0
            for (i = 1; i <= n; i++) {
                f = list[i]; sum = 0; lo = 1e9; hi = -1e9
                c = cos(ah[f]); s = sin(ah[f])
                for (k = 1; k <= seen[f]; k++) {
                    dx = sx[f, k] - ax[f]; dy = sy[f, k] - ay[f]
                    if (dx * dx + dy * dy <= reach * reach) { j = ++count[f]; mx[f, j] = sx[f, k]; my[f, j] = sy[f, k] }
                }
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
