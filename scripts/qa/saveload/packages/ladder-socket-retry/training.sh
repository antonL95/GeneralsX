check() {
    grep -Fq ' create Player_1 LadderSocketRetryFirst ' "$out/continue.txt" || return 0
    grep -Eq '^TEST dock settled frame=221 slot=[0-9]+ sockets=2 alternatives=1 above=0 idle=1$' "$out/continue.log" || {
        printf '%s\n' 'FAIL ladder setup needs one free alternative and an aligned idle AboveWall failure'
        return 1
    }
    awk '
        $1 == "TEST" && $2 == "pkg27" {
            for (i = 4; i <= NF; ++i) {
                split($i, field, "=")
                state[field[1]] = field[2]
            }
            if (FNR == NR && $3 == "frame=221" && state["object"] == "LadderSocketRetryFirst")
                first = state["goal"]
            if (FNR != NR && $3 == "frame=250" && state["object"] == "LadderSocketRetryFirst" && state["approaching"] == 1)
                retry = state["goal"]
            if (FNR != NR && $3 == "frame=252" && state["object"] == "LadderSocketRetrySecond")
                blocked = state["accepted"] == 0 && state["approaching"] == 0 && state["goal"] == zero
            if (FNR != NR && $3 == "frame=270" && state["object"] == "LadderSocketRetryFirst")
                released = state["approaching"] == 0 && state["goal"] == zero
            if (FNR != NR && $3 == "frame=276" && state["object"] == "LadderSocketRetryAfterReset")
                reacquired = state["accepted"] == 1 && state["approaching"] == 1 && state["goal"] == first
        }
        END {
            if (!first || first == zero || !retry || retry == zero || first == retry) {
                print "FAIL ladder did not retry the same wall at a second socket"
                exit 1
            }
            if (!released || !reacquired) {
                print "FAIL reset did not reopen the initial socket"
                exit 1
            }
            if (!blocked) {
                print "FAIL second ladder acquired a socket while the first ladder still targeted the wall"
                exit 1
            }
            print "PASS ladder held both sockets until reset reopened the initial socket"
        }
    ' zero=0.00,0.00,0.00 "$out/continue.log" "$log"
}
