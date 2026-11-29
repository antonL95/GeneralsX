check() {
    covers 1200 || return 0
    awk '
        function absf(v) { return v < 0 ? -v : v }
        function turned(a, b, d) {
            d = absf(a - b)
            if (d > 3.14159265) d = 6.2831853 - d
            return d
        }
        $1 == "TEST" && $2 == "reform-phase" {
            frame = $3 + 0
            tpl = $4
            for (i = 5; i <= NF; ++i) {
                split($i, kv, "=")
                v[kv[1]] = kv[2] + 0
            }
            if (tpl == "HordeReformKnights") {
                if (frame >= 976 && frame <= 1009 && kprev == frame - 1) {
                    ratio = turned(v["facing"], kfacing)
                    if (ratio > wheel_rate) wheel_rate = ratio
                }
                if (frame >= 1011 && !k_snap && kprev == frame - 1 && turned(v["facing"], kfacing) > 1.745329) {
                    k_snap = frame
                    k_snap_scalar = v["scalar"]
                }
                if (k_snap && frame > k_snap && !k_aligned && !v["reforming"]) k_aligned = frame
                if (k_snap && frame > k_snap && !k_launch && v["scalar"] > 0.12 * v["max"]) k_launch = frame
                if (frame == 1095) { k_members = v["members"]; k_err = v["maxErr"] }
                kprev = frame
                kfacing = v["facing"]
            }
            if (tpl == "HordeReformFighters") {
                if (frame >= 1110 && frame < 1160 && !f_snap && fprev == frame - 1 && turned(v["facing"], ffacing) > 0.785398) {
                    f_snap = frame
                    f_max = v["max"]
                }
                if (f_snap && frame == f_snap + 10) f_snap_speed = v["speed"]
                if (frame >= 1160 && !f_rev && fprev == frame - 1 && turned(v["facing"], ffacing) > 2.356194) {
                    f_rev = frame
                    f_rev_min = 1e9
                }
                if (f_rev && frame > f_rev && frame <= f_rev + 10 && v["speed"] < f_rev_min) f_rev_min = v["speed"]
                if (frame == 1200) { f_members = v["members"]; f_err = v["maxErr"] }
                fprev = frame
                ffacing = v["facing"]
            }
        }
        END {
            printf "reform-phases wheel_rate=%.4f k_snap=%d k_snap_scalar=%.4f k_aligned=%d k_launch=%d k_members=%d k_err=%.3f f_snap=%d f_snap_speed=%.4f f_max=%.4f f_rev=%d f_rev_min=%.4f f_members=%d f_err=%.3f\n",
                wheel_rate, k_snap, k_snap_scalar, k_aligned, k_launch, k_members, k_err, f_snap, f_snap_speed, f_max, f_rev, f_rev_min, f_members, f_err
            ok = 1
            if (wheel_rate < 0.06) { print "wheel bounded below the authored fast radius"; ok = 0 }
            if (!k_snap || k_snap_scalar != 0) { print "cavalry reversal snap missing or scalar not cleared"; ok = 0 }
            if (!k_aligned || !k_launch || k_launch - k_aligned > 1 || k_launch < k_aligned) { print "cavalry anchor did not launch on the update after alignment"; ok = 0 }
            if (k_members != 10 || k_err > 30) { print "cavalry formation did not settle"; ok = 0 }
            if (!f_snap || f_snap_speed < 0.5 * f_max) { print "foot anchor held after the snap"; ok = 0 }
            if (!f_rev || f_rev_min < 0.5 * f_max) { print "foot anchor held after the moving reversal"; ok = 0 }
            if (f_members != 15) { print "foot formation did not settle"; ok = 0 }
            exit !ok
        }
    ' "$log"
}
