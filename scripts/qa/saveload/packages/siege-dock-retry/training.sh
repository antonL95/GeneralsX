check() {
    grep -Fq ' create Player_1 SiegeDockRetryLadder ' "$out/continue.txt" || return 0
    grep -Eq '^TEST dock settled frame=221 slot=[0-9]+ sockets=2 alternatives=0 above=0 idle=1$' "$out/continue.log" || {
        printf '%s\n' 'FAIL ladder setup did not produce an aligned idle failure with no alternative socket'
        return 1
    }
    awk '
        $1 == "TEST" && $2 == "pkg27" && $4 == "object=SiegeDockRetryLadder" {
            for (i = 5; i <= NF; i++) {
                split($i, field, "=")
                state[field[1]] = field[2]
            }
            if (FNR == NR && $3 == "frame=221") initial = state["goal"]
            if (FNR != NR && $3 == "frame=290") {
                reserved = state["goal"]
                approaching = state["approaching"]
            }
            if (FNR != NR && $3 == "frame=410") {
                final = state["goal"]
                deployed = state["deployed"]
            }
        }
        END {
            if (!initial || initial == "0.00,0.00,0.00") {
                print "FAIL ladder never selected an initial socket"
                exit 1
            }
            if (reserved != initial || approaching != 1) {
                printf "FAIL waiting ladder changed first socket from %s to %s (approaching=%s)\n", initial, reserved, approaching
                exit 1
            }
            if (final != initial || deployed != 1) {
                printf "FAIL ladder did not deploy at its first socket %s (goal=%s deployed=%s)\n", initial, final, deployed
                exit 1
            }
            printf "PASS ladder retained socket %s and deployed when its wall surface appeared\n", initial
        }
    ' "$out/continue.log" "$log"
}
