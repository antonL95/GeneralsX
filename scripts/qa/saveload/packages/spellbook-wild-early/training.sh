check() {
    grep -Fq 'Command_SpellBookChillWind' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            grep -Eq "^$line\$" "$log" || {
                printf 'spellbook-wild-early %s: no line matches %s\n' "$phase" "$line" >&2
                return 1
            }
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookChillWind ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookCaveBats ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookAOTRScavenger ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookTrollishStew ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookAngmarCitadel ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookChillWind valid=1
COMBATPARTIALS cast frame=262 button=Command_SpellBookCaveBats valid=1
COMBATPARTIALS cast frame=264 button=Command_SpellBookAOTRScavenger valid=1
COMBATPARTIALS cast frame=266 button=Command_SpellBookTrollishStew valid=0
COMBATPARTIALS ready frame=267 button=Command_SpellBookTrollishStew ready=1 readyFrame=250
COMBATPARTIALS cast frame=270 button=Command_SpellBookTrollishStew valid=1
COMBATPARTIALS cast frame=272 button=Command_SpellBookAngmarCitadel valid=0
COMBATPARTIALS ready frame=273 button=Command_SpellBookAngmarCitadel ready=1 readyFrame=250
COMBATPARTIALS cast frame=274 button=Command_SpellBookAngmarCitadel valid=1
COMBATPARTIALS ready frame=280 button=Command_SpellBookChillWind ready=0 readyFrame=5661
COMBATPARTIALS ready frame=280 button=Command_SpellBookCaveBats ready=0 readyFrame=5663
COMBATPARTIALS ready frame=280 button=Command_SpellBookAOTRScavenger ready=0 readyFrame=11065
COMBATPARTIALS ready frame=280 button=Command_SpellBookTrollishStew ready=0 readyFrame=11071
COMBATPARTIALS ready frame=280 button=Command_SpellBookAngmarCitadel ready=0 readyFrame=11075
SPELLPAYLOADS height frame=300 object=PlyrCreeps:SpellGobFoot:0 height=0.0 health=19980.0
SPELLPAYLOADS height frame=300 object=PlyrCreeps:SpellGobFoot:1 height=0.0 health=20000.0
SPELLPAYLOADS height frame=300 object=Player_1:SpellGobFoot:0 height=0.0 health=20000.0
SPELLPAYLOADS height frame=300 object=PlyrCreeps:SpellGobHouse:0 height=0.0 health=20000.0
SPELLPAYLOADS summon frame=300 object=Player_1:SpellBookChillWind:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=300 object=Player_1:WildCaveBats:0 pos=2400,1900 health=2250.0 max=2250.0 justBuilt=1 contained=-1 lifeLeft=1763
SPELLPAYLOADS summon frame=300 object=Player_1:MMScavenger:0 pos=200,200 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=300 object=Player_1:TrollishStew:0 pos=2216,671 health=1000.0 max=1000.0 justBuilt=0 contained=-1 lifeLeft=3571
SPELLPAYLOADS summon frame=300 object=Player_1:WildAngmarCitadel:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=300 object=Player_1:WildBert_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=300 object=Player_1:WildTom_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=300 object=Player_1:WildWilliam_Slaved:0 missing=1
SPELLPAYLOADS summon frame=340 object=Player_1:SpellBookChillWind:0 pos=1900,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:WildCaveBats:0 pos=2400,1900 health=2250.0 max=2250.0 justBuilt=0 contained=-1 lifeLeft=1723
SPELLPAYLOADS summon frame=340 object=Player_1:MMScavenger:0 pos=200,200 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:TrollishStew:0 pos=2216,671 health=1000.0 max=1000.0 justBuilt=0 contained=-1 lifeLeft=3531
SPELLPAYLOADS summon frame=340 object=Player_1:WildAngmarCitadel:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:WildBert_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:WildTom_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:WildWilliam_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:3 health=20000.0 list=MordorUngolDebuff remaining=74 dealt=0.850 taken=1.180 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:4 health=20000.0 list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellGobFoot:1 health=20000.0 list=TrollishStewLeadership remaining=82 dealt=1.150 taken=0.870 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellGobFoot:2 health=20000.0 list=TrollishStewLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellGobBeast:0 health=20000.0 list=TrollishStewLeadership remaining=82 dealt=1.150 taken=0.870 speed=1.000
SPELLPAYLOADS height frame=400 object=Player_1:SpellGobFoot:3 height=0.0 health=11800.0
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:5 health=20000.0 list=AngmarChill remaining=87 dealt=1.000 taken=1.000 speed=0.750
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:6 health=20000.0 list=AngmarChill remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellGobFoot:4 health=20000.0 list=SpellBookAOTRScavenger remaining=76 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellGobBeast:1 health=20000.0 list=SpellBookAOTRScavenger remaining=76 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS summon frame=400 object=Player_1:SpellBookChillWind:0 missing=1
SPELLPAYLOADS summon frame=400 object=Player_1:WildCaveBats:0 pos=2400,1900 health=2250.0 max=2250.0 justBuilt=0 contained=-1 lifeLeft=1663
SPELLPAYLOADS summon frame=400 object=Player_1:MMScavenger:0 pos=200,200 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=400 object=Player_1:TrollishStew:0 pos=2216,671 health=1000.0 max=1000.0 justBuilt=0 contained=-1 lifeLeft=3471
SPELLPAYLOADS summon frame=400 object=Player_1:WildAngmarCitadel:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=400 object=Player_1:WildBert_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=400 object=Player_1:WildTom_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=400 object=Player_1:WildWilliam_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:7 health=20000.0 list=TrollishStewLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellGobFoot:0 health=19980.0 list=SpellBookAOTRScavenger remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS summon frame=450 object=Player_1:SpellBookChillWind:0 missing=1
SPELLPAYLOADS summon frame=450 object=Player_1:WildCaveBats:0 pos=2400,1900 health=2250.0 max=2250.0 justBuilt=0 contained=-1 lifeLeft=1613
SPELLPAYLOADS summon frame=450 object=Player_1:MMScavenger:0 pos=200,200 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=450 object=Player_1:TrollishStew:0 pos=2216,671 health=1000.0 max=1000.0 justBuilt=0 contained=-1 lifeLeft=3421
SPELLPAYLOADS summon frame=450 object=Player_1:WildAngmarCitadel:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=450 object=Player_1:WildBert_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=450 object=Player_1:WildTom_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=450 object=Player_1:WildWilliam_Slaved:0 pos=[0-9,]+ health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellGobFoot:3 health=[0-9.]+ list=MordorUngolDebuff remaining=54 dealt=0.850 taken=1.180 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellGobFoot:4 health=[0-9.]+ list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobFoot:1 health=20000.0 list=TrollishStewLeadership remaining=62 dealt=1.150 taken=0.870 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobFoot:2 health=20000.0 list=TrollishStewLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobBeast:0 health=20000.0 list=TrollishStewLeadership remaining=62 dealt=1.150 taken=0.870 speed=1.000
SPELLPAYLOADS height frame=600 object=Player_1:SpellGobFoot:3 height=0.0 health=15400.0
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellGobFoot:5 health=[0-9.]+ list=AngmarChill remaining=67 dealt=1.000 taken=1.000 speed=0.750
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellGobFoot:6 health=[0-9.]+ list=AngmarChill remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobFoot:4 health=20000.0 list=SpellBookAOTRScavenger remaining=56 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobBeast:1 health=20000.0 list=SpellBookAOTRScavenger remaining=56 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellGobHouse:0 health=20000.0 list=SpellBookAOTRScavenger remaining=-1 dealt=1.000 taken=1.000 speed=1.000
EOF
}
