check() {
    grep -Fq 'Command_SpellBookLorienTrap' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            expect "$line" > /dev/null || return 1
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookLorienTrap ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookLorienTrap valid=1
SPELLPAYLOADS disabled frame=262 object=PlyrCreeps:SpellElvesFoot:0 frozen=-1 paralyzed=-1
COMBATPARTIALS ready frame=268 button=Command_SpellBookLorienTrap ready=0 readyFrame=5661
SPELLPAYLOADS summon frame=268 object=Player_1:SpellBookLorienTrap:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesFoot:0 frozen=119 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesRider:0 frozen=119 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesBeast:0 frozen=119 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesChampion:0 frozen=119 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesPost:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=Player_1:SpellElvesFoot:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=268 object=PlyrCreeps:SpellElvesFoot:1 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesFoot:0 frozen=2 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesRider:0 frozen=2 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesBeast:0 frozen=2 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesChampion:0 frozen=2 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesPost:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=Player_1:SpellElvesFoot:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=385 object=PlyrCreeps:SpellElvesFoot:1 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=400 object=PlyrCreeps:SpellElvesFoot:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=400 object=PlyrCreeps:SpellElvesRider:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=400 object=PlyrCreeps:SpellElvesBeast:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS disabled frame=400 object=PlyrCreeps:SpellElvesChampion:0 frozen=-1 paralyzed=-1
SPELLPAYLOADS summon frame=560 object=Player_1:SpellBookLorienTrap:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=580 object=Player_1:SpellBookLorienTrap:0 missing=1
EOF
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "SPELLPAYLOADS" { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/spellbook-elves-$phase.txt"
    done
    diff -u "$out/spellbook-elves-continue.txt" "$out/spellbook-elves-resume.txt"
}
