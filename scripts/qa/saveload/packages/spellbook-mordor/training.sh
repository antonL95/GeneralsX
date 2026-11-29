state() {
    grep -E "^COMBATPARTIALS state frame=$1 object=$2 health=100\.0 max=100\.0 list=SpellBookWarChant remaining=($3) dealt=$4 taken=$5\$" "$log" > /dev/null || {
        printf 'spellbook-mordor %s frame %s: %s expected remaining=%s dealt=%s taken=%s\n' "$phase" "$1" "$2" "$3" "$4" "$5" >&2
        grep -F "COMBATPARTIALS state frame=$1 object=$2 " "$log" >&2
        return 1
    }
}

summon() {
    grep -E "^SPELLPAYLOADS summon frame=$1 object=$2 $3\$" "$log" > /dev/null || {
        printf 'spellbook-mordor %s frame %s: %s expected %s\n' "$phase" "$1" "$2" "$3" >&2
        grep -F "SPELLPAYLOADS summon frame=$1 object=$2 " "$log" >&2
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
                print "spellbook-mordor: " button " did not start its 180 s recharge after the cast at " cast
                exit 1
            }
        }
    ' "$log"
}

trackers() {
    count=$(awk -v frame="$1" '$1 == "TEST" && $2 == "list" && $3 == frame && $4 == "Player_1" && $5 == "MordorUngolTracker_Summoned" {
        split($8, p, "[=,]"); dx = p[2] - 1900; dy = p[3] - 1650; if (dx * dx + dy * dy <= 75 * 75) n++ } END { print n + 0 }' "$log")
    [ "$count" = 3 ] || {
        printf 'spellbook-mordor %s frame %s: expected 3 summoned trackers near 1900,1650, found %s\n' "$phase" "$1" "$count" >&2
        return 1
    }
}

check() {
    grep -Fq 'Command_SpellBookWarChantMordor' "$out/commands.txt" || return 0
    if covers 255; then
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookWarChantMordor ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookMordorGenericLeadership ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS cast frame=260 button=Command_SpellBookWarChantMordor valid=1' || return 1
        expect 'COMBATPARTIALS cast frame=270 button=Command_SpellBookMordorGenericLeadership valid=0' || return 1
        expect 'COMBATPARTIALS ready frame=274 button=Command_SpellBookMordorGenericLeadership ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS cast frame=275 button=Command_SpellBookMordorGenericLeadership valid=1' || return 1
    fi
    if covers 268; then
        state 268 Player_1:SpellMordorFoot:0 '179[2-9]|1800' 1.250 0.800 || return 1
        state 268 Player_1:SpellMordorRider:0 '179[2-9]|1800' 1.250 0.800 || return 1
        state 268 Player_1:SpellMordorBeast:0 -1 1.000 1.000 || return 1
        state 268 Player_1:SpellMordorChampion:0 -1 1.000 1.000 || return 1
        state 268 Player_1:SpellMordorFoot:1 -1 1.000 1.000 || return 1
        state 268 PlyrCreeps:SpellMordorFoot:0 -1 1.000 1.000 || return 1
        recharged 260 268 Command_SpellBookWarChantMordor || return 1
    fi
    if covers 283; then
        recharged 275 283 Command_SpellBookMordorGenericLeadership || return 1
    fi
    if covers 320; then
        summon 320 Player_1:MordorUngolTrackersSummonEgg:0 'missing=1' || return 1
        summon 320 Player_1:MordorUngolTrackerHorde_Summoned:0 'pos=1900,1650 health=1\.0 max=1\.0 justBuilt=0 contained=3 lifeLeft=17[89][0-9]' || return 1
        summon 320 Player_1:MordorUngolTrackerHorde_Summoned:1 'missing=1' || return 1
        trackers 320 || return 1
    fi
    fire=PlyrCreeps:SpellMordorFireTarget:0
    rest='justBuilt=0 contained=-1 lifeLeft=-1'
    if covers 255; then
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookRainOfFire ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS cast frame=285 button=Command_SpellBookRainOfFire valid=1' || return 1
    fi
    if covers 293; then
        expect 'COMBATPARTIALS ready frame=293 button=Command_SpellBookRainOfFire ready=0 readyFrame=21886' || return 1
        summon 293 Player_1:SpellBookRainOfFire:0 "pos=2200,2100 health=1\\.0 max=1\\.0 $rest" || return 1
        summon 293 Player_1:SpellBookRainOfFire:1 'missing=1' || return 1
    fi
    if covers 392; then
        summon 362 $fire "pos=2200,2100 health=20000\\.0 max=20000\\.0 $rest" || return 1
        summon 392 $fire "pos=2200,2100 health=20000\\.0 max=20000\\.0 $rest" || return 1
    fi
    if covers 401; then
        summon 400 $fire "pos=2200,2100 health=19995\\.0 max=20000\\.0 $rest" || return 1
        summon 401 $fire "pos=2200,2100 health=12745\\.0 max=20000\\.0 $rest" || return 1
        summon 400 PlyrCreeps:SpellMordorFireTarget:1 "pos=2200,2000 health=20000\\.0 max=20000\\.0 $rest" || return 1
        summon 401 PlyrCreeps:SpellMordorFireTarget:1 "pos=2200,2000 health=16792\\.9 max=20000\\.0 $rest" || return 1
        expect "SPELLPAYLOADS height frame=401 object=PlyrCreeps:SpellMordorFireTarget:2 height=40.0 health=20000.0" || return 1
    fi
    if covers 300; then
        expect "SPELLPAYLOADS height frame=300 object=PlyrCreeps:SpellMordorFireTarget:2 height=40.0 health=20000.0" || return 1
    fi
    if covers 420; then
        expect "SPELLPAYLOADS height frame=420 object=PlyrCreeps:SpellMordorFireTarget:2 height=40.0 health=20000.0" || return 1
        summon 420 PlyrCreeps:SpellMordorFireFoot:0 "pos=2390,2100 health=100\\.0 max=100\\.0 $rest" || return 1
        summon 420 PlyrCreeps:SpellMordorFireFoot:1 'missing=1' || return 1
        summon 420 Player_1:SpellMordorFireFoot:0 'missing=1' || return 1
        summon 420 Player_1:SpellBookRainOfFire:0 "pos=2200,2100 health=1\\.0 max=1\\.0 $rest" || return 1
    fi
    if covers 600; then
        summon 600 PlyrCreeps:SpellMordorFireFoot:0 "pos=2390,2100 health=100\\.0 max=100\\.0 $rest" || return 1
        summon 600 Player_1:SpellBookRainOfFire:0 'missing=1' || return 1
    fi
    if covers 1100; then
        state 1100 Player_1:SpellMordorFoot:0 '9[5-7][0-9]' 1.250 0.800 || return 1
        summon 1100 Player_1:MordorUngolTrackerHorde_Summoned:0 'pos=1900,1650 health=1\.0 max=1\.0 justBuilt=0 contained=3 lifeLeft=(99[0-9]|10[01][0-9])' || return 1
    fi
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '($1 == "COMBATPARTIALS" && $2 == "state") || ($1 == "SPELLPAYLOADS") { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/spellbook-mordor-$phase.txt"
    done
    diff -u "$out/spellbook-mordor-continue.txt" "$out/spellbook-mordor-resume.txt"
}
