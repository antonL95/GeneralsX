prepare() {
    frame=300
    while [ "$frame" -le 1120 ] && [ "$frame" -le "$end" ]; do
        printf '%s probe-world * MordorWitchKingOnFellBeast 0\n' "$frame"
        printf '%s probe-world * SpiderLair 0\n' "$frame"
        printf '%s giant-bird-route-trace Player_1 MordorWitchKingOnFellBeast 0\n' "$frame"
        frame=$((frame + 1))
    done
}

check() {
    covers 300 && covers 1120 || return 0
    awk -F'\t' -v fps=30 '
        function dist(frame) { return sqrt((x[frame] - 589.298) ^ 2 + (y[frame] - 573.668) ^ 2) }
        function near(value, wanted, tolerance, label) {
            if (value < wanted - tolerance || value > wanted + tolerance) {
                printf "swoop-probe %s=%.1f wanted %.1f within %.1f\n", label, value, wanted, tolerance
                failed++
            }
        }
        function checkRecovery(strike, swoop,    sample, prior, cursor, planar, minCursor, minPlanar, cruise) {
            minCursor = minPlanar = 1000000
            for (sample = strike + 12; sample <= strike + 54; sample += fps / 5) {
                prior = sample - fps / 5
                if (!(prior in route) || !(sample in route) || !(prior in z) || !(sample in z)) {
                    printf "swoop recovery %d missing route samples at %d and %d\n", swoop, prior, sample
                    failed++
                    return
                }
                cursor = route[sample] - route[prior]
                planar = sqrt((x[sample] - x[prior]) ^ 2 + (y[sample] - y[prior]) ^ 2)
                if (cursor < minCursor) minCursor = cursor
                if (planar < minPlanar) minPlanar = planar
            }
            cruise = 0
            for (sample = strike + 1; sample <= strike + 4 * fps; ++sample)
                if ((sample in z) && z[sample] >= z[300] - 2) { cruise = sample - strike; break }
            printf "swoop recovery %d min_cursor_per_tick=%.2f min_planar_per_tick=%.2f cruise_frames=%d\n",
                swoop, minCursor, minPlanar, cruise
            if (minCursor < 8 || minPlanar < 8 || cruise == 0 || cruise > 78) {
                printf "FAIL swoop recovery %d stalled or took more than 78 frames to regain cruise height\n", swoop
                failed++
            }
        }
        /^TEST giant-bird-route / {
            count = split($0, words, " ")
            for (i = 3; i <= count; ++i) {
                split(words[i], field, "=")
                row[field[1]] = field[2] + 0
            }
            route[row["frame"]] = row["distance"]
        }
        $1 == "PROBE" && ($4 == "MordorWitchKingOnFellBeast" || $4 == "SpiderLair") {
            split($6, p, "[=,]")
            if ($4 == "SpiderLair") {
                if ((p[2] - 589.298) ^ 2 + (p[3] - 573.668) ^ 2 > 4) next
                split($8, h, "=")
                if (last_health != "" && h[2] + 0 < last_health + 0) { hit[++hits] = $2; damage[hits] = last_health - h[2] }
                last_health = h[2]
            } else {
                x[$2] = p[2]; y[$2] = p[3]; z[$2] = p[4]
            }
        }
        END {
            printf "swoop-probe cruise=%.1f hits=%d\n", z[300], hits
            near(z[300], 181, 2, "cruise")
            near(hits, 3, 0, "hits")
            for (k = 1; k <= hits && k <= 3; ++k) {
                low = high = 0
                for (f = hit[k] - fps; f <= hit[k] + fps; ++f)
                    if (f in z && (!low || z[f] < z[low])) low = f
                until = (k < hits) ? hit[k + 1] : hit[k] + 4 * fps
                for (f = hit[k]; f <= until; ++f)
                    if (f in z && (!high || z[f] > z[high])) high = f
                printf "swoop-probe swoop=%d hit=%d damage=%.1f hit_d=%.1f hit_z=%.1f low_d=%.1f low_z=%.1f high_d=%.1f high_z=%.1f period=%.2f\n", \
                    k, hit[k], damage[k], dist(hit[k]), z[hit[k]], dist(low), z[low], dist(high), z[high], (k > 1 ? (hit[k] - hit[k - 1]) / fps : 0)
                near(dist(low), 20, 15, "low_d" k)
                near(z[low], 83, 8, "low_z" k)
                if (k < 3) near(dist(high), 193, 20, "high_d" k)
                if (k < 3) near(z[high], 196, 10, "high_z" k)
                if (k < 3) checkRecovery(hit[k], k)
            }
            exit failed > 0
        }
    ' "$log"
}

compare() {
    for phase_name in continue resume; do
        awk -v frame="$save_frame" '/^TEST giant-bird-route frame=/ && substr($3, 7) + 0 > frame' \
            "$out/$phase_name.log" > "$out/swoop-probe-$phase_name.trace"
    done
    cmp "$out/swoop-probe-continue.trace" "$out/swoop-probe-resume.trace"
}
