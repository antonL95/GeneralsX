#!/bin/sh
set -eu

awk '
    $1 == "AI_FLAG_CAPTURE" && $2 == 184 && $3 == 4 { rider = $4 }
    $1 == "AI_ROAMING_DEFENSE" && $2 == 184 && $3 == 4 { roaming = $4 }
    END {
        if (!rider) {
            print "FAIL stress f184 did not reach the Easy AI roaming decision" > "/dev/stderr"
            exit 1
        }
        if (roaming != rider) {
            printf "FAIL stress f184 expected roaming order for rider %d\n", rider > "/dev/stderr"
            exit 1
        }
        printf "PASS stress f184 issued roaming defense for rider %d\n", rider
    }
' "${1:?usage: check-easy-roaming.sh STRESS_LOG}"
