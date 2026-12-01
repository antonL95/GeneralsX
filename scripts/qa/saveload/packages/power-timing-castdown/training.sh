events() {
    awk -v object=SpellBookCastDownObject -v phases=CastDownPhase '
        $1 == "TEST" && $2 == "powergap-objects" && $4 == "template=" object {
            split($3, f, "="); split($6, left, "=")
            born = f[2] + left[2] - 300
        }
        $1 == "TEST" && $2 == "damage" && index($4, "weapon=" phases) == 1 { line[++n] = $0 }
        END {
            for (i = 1; i <= n; i++) {
                count = split(line[i], field, " ")
                split(field[3], f, "=")
                split(field[count], h, /=|->/)
                match(line[i], /victim=[0-9]+\([A-Za-z0-9_]+\)/)
                split(substr(line[i], RSTART + 7, RLENGTH - 8), v, "(")
                printf "TEST power-event frame=%d born=%d rel=%d target=%s id=%d damage=%.1f\n", f[2], born, f[2] - born, v[2], v[1], h[2] - h[3]
            }
        }
    ' "$log"
}

check() {
    covers 740 || return 0
    expect 'CMDTRIGGER cast frame=600 player=Player_1 button=Command_SpellBookCastDown slot=11 valid=1' || return 1
    events > "$out/power-events-$phase.txt"
    awk -v expected='ElvenCitadel 1 36 825 1;ElvenCitadel 2 48 825 1;ElvenCitadel 3 66 687.5 1;ElvenCitadel 4 114 412.5 1;ElvenPorter 1 48 75 2;ElvenPorter 2 66 62.5 2;ElvenPorter 3 114 37.5 2' '
        BEGIN {
            n = split(expected, rows, ";")
            for (i = 1; i <= n; i++) {
                split(rows[i], e, " ")
                at[e[1] " " e[2]] = e[3]
                amount[e[1] " " e[2]] = e[4]
                targets[e[1] " " e[2]] = e[5]
            }
        }
        {
            split($5, r, "="); split($6, t, "="); split($7, id, "="); split($8, d, "=")
            key = t[2] " " (++hits[id[2]])
            if (!(key in at))
                next
            matched[key]++
            if (r[2] < at[key] - 6 || r[2] > at[key] + 6 || d[2] < amount[key] - 1 || d[2] > amount[key] + 1) {
                printf "power-timing: %s expected rel=%d+-6 damage=%.1f, got rel=%d damage=%.1f\n", key, at[key], amount[key], r[2], d[2]
                bad = 1
            }
        }
        END {
            for (key in at)
                if (matched[key] != targets[key]) {
                    printf "power-timing: %s matched %d of %d targets\n", key, matched[key], targets[key]
                    bad = 1
                }
            exit bad
        }
    ' "$out/power-events-$phase.txt" || {
        cat "$out/power-events-$phase.txt"
        return 1
    }
}
