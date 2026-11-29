prepare() {
    [ "$end" -ge 1450 ] || return 0
    awk -v end="$end" 'BEGIN {
        for (frame = 250; frame <= end && frame <= 1450; frame += 10) {
            if (frame > 1140 && frame < 1450) continue
            print frame, "exit-handoff-sample Player_1 ShireShirriffsQuarters 0 -"
            print frame, "exit-handoff-sample Player_1 GondorStable 0 -"
        }
    }'
}

check() {
    covers 1450 || return 0
    awk '
        function field(name,    i, parts) {
            for (i = 5; i <= NF; ++i) {
                split($i, parts, "=")
                if (parts[1] == name) return parts[2]
            }
            return ""
        }
        $1 == "TEST" && $2 == "exit-handoff" {
            state = field("state") + 0
            slotdist = field("slotdist") + 0
            pending = field("pending") + 0
            split(field("pos"), xy, ",")
            if (pending && state == 7) { exiting[$4]++; delete idle[$5] }
            else if (pending && state != 0) { if (!reported[$5]++) { printf "frame %d %s member %s pending in state %d\n", $3, $4, $5, state; failed = 1 } }
            else if (pending && !($5 in idle)) { idle[$5] = 1; idleX[$5] = xy[1]; idleY[$5] = xy[2] }
            else if (pending && (xy[1] - idleX[$5]) ^ 2 + (xy[2] - idleY[$5]) ^ 2 > 400 && !reported[$5]++) { printf "frame %d %s member %s steered while pending\n", $3, $4, $5; failed = 1 }
            if ($3 == 1450) {
                settled[$4]++
                if (pending) { printf "frame 1450 %s member %s never admitted\n", $4, $5; failed = 1 }
                if (state == 7) { printf "frame 1450 %s member %s still on exit path\n", $4, $5; failed = 1 }
                if (slotdist > 60) { printf "frame 1450 %s member %s far from slot (%.1f)\n", $4, $5, slotdist; failed = 1 }
            }
        }
        END {
            split("ShireShirriffsQuarters GondorStable", producers, " ")
            for (i = 1; i <= 2; ++i) {
                p = producers[i]
                if (!exiting[p] || settled[p] < 4) { printf "incomplete exit-handoff samples for %s (exiting=%d settled=%d)\n", p, exiting[p] + 0, settled[p] + 0; failed = 1 }
            }
            exit failed
        }
    ' "$log"
}
