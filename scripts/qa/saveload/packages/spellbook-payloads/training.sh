state() {
    grep -E "^COMBATPARTIALS state frame=$1 object=$2 health=$3 max=100\.0 list=$4 remaining=($5) dealt=$6 taken=$7\$" "$log" > /dev/null || {
        printf 'spellbook-payloads %s frame %s: %s expected health=%s remaining=%s dealt=%s taken=%s\n' "$phase" "$1" "$2" "$3" "$5" "$6" "$7" >&2
        grep -F "COMBATPARTIALS state frame=$1 object=$2 " "$log" >&2
        return 1
    }
}

recharged() {
    awk -v cast="$1" -v probe="$2" -v button="$3" '
        $1 == "COMBATPARTIALS" && $2 == "ready" && $3 == "frame=" probe && $4 == "button=" button {
            split($6, value, "=")
            found = $5 == "ready=0" && value[2] >= cast + 5400 && value[2] <= probe + 5400
        }
        END {
            if (!found) {
                print "spellbook-payloads: " button " did not start its 180 s recharge after the cast at " cast
                exit 1
            }
        }
    ' "$log"
}

check() {
    if covers 255; then
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookGondorHeal ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookRallyingCallGondor ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS cast frame=260 button=Command_SpellBookGondorHeal valid=1' || return 1
        expect 'COMBATPARTIALS cast frame=270 button=Command_SpellBookRallyingCallGondor valid=1' || return 1
    fi
    if covers 268; then
        state 268 Player_1:SpellPayloadFixedFoot:0 80.0 - -1 1.000 1.000 || return 1
        state 268 Player_1:SpellPayloadFixedFoot:1 100.0 - -1 1.000 1.000 || return 1
        state 268 Player_1:SpellPayloadFixedRider:0 80.0 - -1 1.000 1.000 || return 1
        state 268 Player_1:SpellPayloadFixedBeast:0 40.0 - -1 1.000 1.000 || return 1
        state 268 Player_1:SpellPayloadFixedChampion:0 80.0 - -1 1.000 1.000 || return 1
        state 268 Player_1:SpellPayloadFixedFoot:2 40.0 - -1 1.000 1.000 || return 1
        grep -E '^COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellPayloadFixedFoot:0 health=40\.0 ' "$log" | grep -q . || {
            echo 'spellbook-payloads: the enemy wounded foot was healed or missing' >&2
            return 1
        }
        recharged 260 268 Command_SpellBookGondorHeal || return 1
    fi
    if covers 278; then
        list=SpellBookRallyingCallModifier
        state 278 Player_1:SpellPayloadFoot:0 100.0 $list '179[2-9]|1800' 1.250 0.800 || return 1
        state 278 Player_1:SpellPayloadRider:0 100.0 $list '179[2-9]|1800' 1.250 0.800 || return 1
        state 278 Player_1:SpellPayloadBeast:0 100.0 $list -1 1.000 1.000 || return 1
        state 278 Player_1:SpellPayloadChampion:0 100.0 $list -1 1.000 1.000 || return 1
        state 278 Player_1:SpellPayloadFoot:1 100.0 $list -1 1.000 1.000 || return 1
        state 278 PlyrCreeps:SpellPayloadFoot:0 100.0 $list -1 1.000 1.000 || return 1
        recharged 270 278 Command_SpellBookRallyingCallGondor || return 1
    fi
    if covers 1100; then
        state 1100 Player_1:SpellPayloadFoot:0 100.0 SpellBookRallyingCallModifier '9[67][0-9]' 1.250 0.800 || return 1
        state 1100 Player_1:SpellPayloadFixedFoot:0 80.0 - -1 1.000 1.000 || return 1
    fi
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "COMBATPARTIALS" && $2 == "state" { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/spellbook-payloads-$phase.txt"
    done
    diff -u "$out/spellbook-payloads-continue.txt" "$out/spellbook-payloads-resume.txt"
}
