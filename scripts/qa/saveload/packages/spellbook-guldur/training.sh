check() {
    grep -Fq 'Command_SpellBookGuldurWither' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            expect "$line" > /dev/null || return 1
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookGuldurWither ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookGuldurWither valid=1
SPELLPAYLOADS summon frame=261 object=Player_1:GuldurWitherEgg:0 missing=1
SPELLPAYLOADS summon frame=262 object=Player_1:GuldurWitherEgg:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=5
SPELLPAYLOADS summon frame=264 object=Player_1:GuldurWitherEgg:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=3
COMBATPARTIALS state frame=264 object=PlyrCreeps:SpellGuldurFort:0 health=5000.0 max=5000.0 list=GuldurWither remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS ready frame=268 button=Command_SpellBookGuldurWither ready=0 readyFrame=16461
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellGuldurFort:0 health=3000.0 max=5000.0 list=GuldurWither remaining=899 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellGuldurCitadel:0 health=4000.0 max=5000.0 list=GuldurWither remaining=899 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellGuldurFoot:0 health=5000.0 max=5000.0 list=GuldurWither remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellGuldurFort:0 health=5000.0 max=5000.0 list=GuldurWither remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellGuldurFort:1 health=5000.0 max=5000.0 list=GuldurWither remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=600 object=PlyrCreeps:SpellGuldurFort:0 health=3000.0 max=5000.0 list=GuldurWither remaining=567 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:SpellGuldurFort:0 health=3000.0 max=5000.0 list=GuldurWither remaining=17 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:SpellGuldurCitadel:0 health=4000.0 max=5000.0 list=GuldurWither remaining=17 dealt=1.000 taken=1.000
COMBATPARTIALS ready frame=255 button=Command_SpellBookGuldurChillOfGrave ready=1 readyFrame=250
COMBATPARTIALS cast frame=270 button=Command_SpellBookGuldurChillOfGrave valid=1
COMBATPARTIALS ready frame=278 button=Command_SpellBookGuldurChillOfGrave ready=0 readyFrame=5671
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellGuldurChillFoot:0 health=100.0 list=GuldurChillOfGrave remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=310 object=PlyrCreeps:SpellGuldurChillFoot:0 health=91.0 list=GuldurChillOfGrave remaining=591 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=310 object=Player_1:SpellGuldurChillFoot:0 health=100.0 list=GuldurChillOfGrave remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=460 object=PlyrCreeps:SpellGuldurChillFoot:0 health=82.0 list=GuldurChillOfGrave remaining=441 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=610 object=PlyrCreeps:SpellGuldurChillFoot:0 health=73.0 list=GuldurChillOfGrave remaining=291 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=750 object=PlyrCreeps:SpellGuldurChillFoot:0 health=73.0 list=GuldurChillOfGrave remaining=151 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=755 object=PlyrCreeps:SpellGuldurChillFoot:0 health=64.0 list=GuldurChillOfGrave remaining=146 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=770 object=PlyrCreeps:SpellGuldurChillFoot:0 health=64.0 list=GuldurChillOfGrave remaining=131 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=900 object=PlyrCreeps:SpellGuldurChillFoot:0 health=64.0 list=GuldurChillOfGrave remaining=1 dealt=1.000 taken=1.000 speed=0.700
SPELLPAYLOADS buff frame=900 object=Player_1:SpellGuldurChillFoot:0 health=100.0 list=GuldurChillOfGrave remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS height frame=240 object=PlyrCreeps:SpellGuldurDotSaveVictim:0 height=0.0 health=95.0
SPELLPAYLOADS height frame=262 object=PlyrCreeps:SpellGuldurDotSaveVictim:0 height=0.0 health=90.0
SPELLPAYLOADS height frame=300 object=PlyrCreeps:SpellGuldurDotSaveVictim:0 height=0.0 health=85.0
SPELLPAYLOADS height frame=430 object=PlyrCreeps:SpellGuldurDotSaveVictim:0 height=0.0 health=60.0
SPELLPAYLOADS height frame=460 object=PlyrCreeps:SpellGuldurDotSaveVictim:0 height=0.0 health=55.0
SPELLPAYLOADS height frame=299 object=PlyrCreeps:SpellGuldurChillFoot:2 height=30.0 health=100.0
SPELLPAYLOADS height frame=299 object=PlyrCreeps:SpellGuldurChillFoot:3 height=15.0 health=100.0
SPELLPAYLOADS height frame=320 object=PlyrCreeps:SpellGuldurChillFoot:1 height=0.0 health=50.0
SPELLPAYLOADS height frame=320 object=PlyrCreeps:SpellGuldurChillFoot:2 height=30.0 health=100.0
SPELLPAYLOADS height frame=320 object=PlyrCreeps:SpellGuldurChillFoot:3 height=15.0 health=50.0
SPELLPAYLOADS height frame=299 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=100.0
SPELLPAYLOADS height frame=302 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=95.0
SPELLPAYLOADS height frame=340 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=90.0
SPELLPAYLOADS height frame=350 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=85.0
SPELLPAYLOADS height frame=500 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=60.0
SPELLPAYLOADS height frame=560 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=55.0
SPELLPAYLOADS height frame=700 object=PlyrCreeps:SpellGuldurChillFoot:4 height=0.0 health=55.0
SPELLPAYLOADS height frame=302 object=PlyrCreeps:SpellGuldurChillFoot:5 height=0.0 health=95.0
SPELLPAYLOADS height frame=340 object=PlyrCreeps:SpellGuldurChillFoot:5 height=0.0 health=90.0
SPELLPAYLOADS height frame=350 object=PlyrCreeps:SpellGuldurChillFoot:5 height=0.0 health=88.0
SPELLPAYLOADS height frame=500 object=PlyrCreeps:SpellGuldurChillFoot:5 height=0.0 health=63.0
SPELLPAYLOADS height frame=700 object=PlyrCreeps:SpellGuldurChillFoot:5 height=0.0 health=63.0
EOF
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "SPELLPAYLOADS" || ($1 == "COMBATPARTIALS" && $2 == "state") { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/spellbook-guldur-$phase.txt"
    done
    diff -u "$out/spellbook-guldur-continue.txt" "$out/spellbook-guldur-resume.txt"
}
