summon() {
    grep -E "^SPELLPAYLOADS summon frame=$1 object=Player_1:$2 $3\$" "$log" > /dev/null || {
        printf 'spellbook-payloads-2 %s frame %s: %s expected %s\n' "$phase" "$1" "$2" "$3" >&2
        grep -F "SPELLPAYLOADS summon frame=$1 object=Player_1:$2 " "$log" >&2
        return 1
    }
}

ping() {
    grep -E "^COMBATPARTIALS state frame=$1 object=Player_1:$2 health=$3 max=100\.0 " "$log" > /dev/null || {
        printf 'spellbook-payloads-2 %s frame %s: %s expected health %s after the heal ping\n' "$phase" "$1" "$2" "$3" >&2
        grep -F "COMBATPARTIALS state frame=$1 object=Player_1:$2 " "$log" >&2
        return 1
    }
}

check() {
    tower=GondorSentryTower_Independant:0
    archer=GondorArcherSummonedBarricade_Slaved
    if covers 255; then
        expect 'COMBATPARTIALS ready frame=255 button=Command_SpellBookLoneTowerGondor ready=1 readyFrame=250' || return 1
        expect 'COMBATPARTIALS cast frame=260 button=Command_SpellBookLoneTowerGondor valid=1' || return 1
    fi
    if covers 270; then
        ping 270 SpellPingFoot:0 80.0 || return 1
        ping 270 SpellPingFoot:1 40.0 || return 1
        ping 270 SpellPingChampion:0 40.0 || return 1
    fi
    if covers 320; then
        ping 320 SpellPingFoot:0 80.0 || return 1
        summon 320 HealSpellHordeReplenishPing:0 'missing=1' || return 1
    fi
    if covers 268; then
        summon 268 $tower 'pos=2200,2100 health=2800\.0 max=2800\.0 justBuilt=1 contained=-1 lifeLeft=-1' || return 1
        summon 268 $archer:0 'missing=1' || return 1
        expect 'COMBATPARTIALS ready frame=268 button=Command_SpellBookLoneTowerGondor ready=0 readyFrame=11061' || return 1
    fi
    if covers 405; then
        summon 405 $tower 'pos=2200,2100 health=2800\.0 max=2800\.0 justBuilt=1 contained=-1 lifeLeft=-1' || return 1
        summon 405 $archer:0 'missing=1' || return 1
    fi
    if covers 600; then
        summon 600 $tower 'pos=2200,2100 health=2800\.0 max=2800\.0 justBuilt=0 contained=-1 lifeLeft=-1' || return 1
        for ordinal in 0 1 2 3; do
            summon 600 $archer:$ordinal 'pos=2(1[89][0-9]|2[01][0-9]),2(0[89][0-9]|1[01][0-9]) health=[0-9.]+ max=[0-9.]+ justBuilt=0 contained=-1 lifeLeft=-1' || return 1
        done
        summon 600 $archer:4 'missing=1' || return 1
    fi
    if covers 710; then
        summon 710 $tower 'missing=1' || return 1
        summon 710 $archer:0 'missing=1' || return 1
    fi
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "SPELLPAYLOADS" || ($1 == "COMBATPARTIALS" && $2 == "state") { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/spellbook-payloads-2-$phase.txt"
    done
    diff -u "$out/spellbook-payloads-2-continue.txt" "$out/spellbook-payloads-2-resume.txt"
}
