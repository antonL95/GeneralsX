check() {
    if covers 998; then
        awk '
            $1 == "TEST" && $2 == "group-layout" && $3 == "slot" && $4 == "frame=998" {
                n++
                split($7, along, "="); split($8, lateral, "=")
                want = ""
                if ($5 == "object=GroupLayoutKnight:0") want = "-55.0 60.0"
                if ($5 == "object=GroupLayoutKnight:1") want = "-55.0 -60.0"
                if ($5 == "object=GroupLayoutFoot:0") want = "-110.0 0.0"
                if ($5 == "object=GroupLayoutHero:0") want = "0.0 0.0"
                if (along[2] " " lateral[2] != want) {
                    printf "group-formation-layout: %s slot %s %s, expected %s\n", $5, along[2], lateral[2], want
                    bad = 1
                }
            }
            END { if (n != 4 || bad) { printf "group-formation-layout: %d route slots\n", n; exit 1 } }
        ' "$log" || return 1
    fi
    if covers 1005; then
        expect "TEST group-layout script frame=1005 action=1 units=3"
        awk '
            $1 == "TEST" && $2 == "group-layout" && $3 == "script-slot" && $4 == "frame=1005" {
                n++
                split($7, along, "="); split($8, lateral, "="); split($10, state, "=")
                want = ""
                if ($5 == "object=GroupLayoutScriptKnight:0") want = "0.0 -90.0"
                if ($5 == "object=GroupLayoutScriptKnight:1") want = "-55.0 -30.0"
                if ($5 == "object=GroupLayoutScriptFoot:0") want = "0.0 0.0"
                if (along[2] " " lateral[2] != want || state[2] != 32 || $5 !~ /:/ || index($0, "tagged=1") == 0) {
                    printf "group-formation-layout: %s script slot %s %s state %s, expected %s\n", $5, along[2], lateral[2], state[2], want
                    bad = 1
                }
            }
            END { if (n != 3 || bad) { printf "group-formation-layout: %d script slots\n", n; exit 1 } }
        ' "$log" || return 1
    fi
}
