check() {
    grep -Fq 'Command_SpellBookHaradrimRaiders' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            grep -Eq "^$line\$" "$log" || {
                printf 'spellbook-mordor-summons %s: no line matches %s\n' "$phase" "$line" >&2
                return 1
            }
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookHaradrimRaiders ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookBarricade ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookIndustryMordor ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookShelobSummon ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookWraith ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookHaradrimRaiders valid=0
COMBATPARTIALS ready frame=261 button=Command_SpellBookHaradrimRaiders ready=1 readyFrame=250
COMBATPARTIALS cast frame=262 button=Command_SpellBookHaradrimRaiders valid=1
COMBATPARTIALS cast frame=263 button=Command_SpellBookIndustryMordor valid=0
COMBATPARTIALS cast frame=264 button=Command_SpellBookBarricade valid=0
COMBATPARTIALS ready frame=265 button=Command_SpellBookBarricade ready=1 readyFrame=250
COMBATPARTIALS ready frame=265 button=Command_SpellBookIndustryMordor ready=1 readyFrame=250
COMBATPARTIALS cast frame=266 button=Command_SpellBookBarricade valid=1
COMBATPARTIALS cast frame=270 button=Command_SpellBookIndustryMordor valid=1
COMBATPARTIALS cast frame=272 button=Command_SpellBookShelobSummon valid=0
COMBATPARTIALS ready frame=273 button=Command_SpellBookShelobSummon ready=1 readyFrame=250
COMBATPARTIALS cast frame=274 button=Command_SpellBookShelobSummon valid=1
COMBATPARTIALS cast frame=276 button=Command_SpellBookWraith valid=0
COMBATPARTIALS ready frame=277 button=Command_SpellBookWraith ready=1 readyFrame=250
COMBATPARTIALS cast frame=278 button=Command_SpellBookWraith valid=1
COMBATPARTIALS ready frame=280 button=Command_SpellBookHaradrimRaiders ready=0 readyFrame=11063
COMBATPARTIALS ready frame=280 button=Command_SpellBookBarricade ready=0 readyFrame=11067
COMBATPARTIALS ready frame=280 button=Command_SpellBookIndustryMordor ready=0 readyFrame=11071
COMBATPARTIALS ready frame=280 button=Command_SpellBookShelobSummon ready=0 readyFrame=16475
COMBATPARTIALS ready frame=280 button=Command_SpellBookWraith ready=0 readyFrame=16479
SPELLPAYLOADS summon frame=280 object=Player_1:MordorBarricade:0 pos=1900,1300 health=3000.0 max=3000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=290 object=Player_1:MordorHaradrimRiderHorde_Summoned:0 missing=1
COMBATPARTIALS state frame=300 object=Player_1:MordorArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=8971 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:MordorSlaughterHouse:0 health=2000.0 max=2000.0 list=SpellBookIndustryMordor remaining=8971 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:MordorArmory:1 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:MordorArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:SpellRedHouse:3 health=20000.0 max=20000.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=300 object=Player_1:MordorBarricade:0 pos=1900,1300 health=3000.0 max=3000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=320 object=Player_1:MordorBarricade:0 pos=1900,1300 health=3000.0 max=3000.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellRedFoot:0 health=19300.0 list=SaenathraFeastDebuff remaining=86 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=400 object=Player_1:SpellRedFoot:1 health=20000.0 list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellRedFoot:1 health=20000.0 list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS summon frame=400 object=Player_1:MordorShelob_Summon:0 pos=[0-9,]+ health=7500.0 max=7500.0 justBuilt=0 contained=-1 lifeLeft=2875
SPELLPAYLOADS summon frame=400 object=Player_1:MordorShelobWeb:0 pos=2200,700 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=775
SPELLPAYLOADS summon frame=400 object=Player_1:MordorHaradrimRiderHorde_Summoned:0 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=10 lifeLeft=1724
SPELLPAYLOADS summon frame=400 object=Player_1:MordorFellBeast_Summoned:0 pos=[0-9,]+ health=6000.0 max=6000.0 justBuilt=0 contained=0 lifeLeft=1679
SPELLPAYLOADS summon frame=400 object=Player_1:MordorHaradrimRiderHorde_Summoned:1 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=10 lifeLeft=1724
SPELLPAYLOADS summon frame=400 object=Player_1:MordorFellBeast_Summoned:1 pos=[0-9,]+ health=6000.0 max=6000.0 justBuilt=0 contained=0 lifeLeft=1679
SPELLPAYLOADS summon frame=400 object=Player_1:MordorHaradrimRiderHorde_Summoned:2 missing=1
SPELLPAYLOADS summon frame=400 object=Player_1:MordorFellBeast_Summoned:2 missing=1
SPELLPAYLOADS summon frame=400 object=Player_1:MordorSpiderlingHorde_Summoned:0 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=3 lifeLeft=2875
SPELLPAYLOADS summon frame=400 object=Player_1:MordorSpiderlingHorde_Summoned:1 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=3 lifeLeft=2875
SPELLPAYLOADS summon frame=400 object=Player_1:MordorSpiderlingHorde_Summoned:2 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=3 lifeLeft=2875
SPELLPAYLOADS summon frame=400 object=Player_1:MordorSpiderlingHorde_Summoned:3 missing=1
SPELLPAYLOADS summon frame=400 object=Player_1:MordorArcherSummonedBarricade_Slaved:3 pos=[0-9,]+ health=125.0 max=125.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=400 object=Player_1:MordorArcherSummonedBarricade_Slaved:4 missing=1
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellRedFoot:0 health=[0-9.]+ list=SaenathraFeastDebuff remaining=66 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=600 object=Player_1:SpellRedFoot:1 health=[0-9.]+ list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellRedFoot:1 health=[0-9.]+ list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=PlyrCreeps:SpellRedFoot:0 health=[0-9.]+ list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=Player_1:SpellRedFoot:1 health=[0-9.]+ list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=PlyrCreeps:SpellRedFoot:1 health=[0-9.]+ list=SaenathraFeastDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS summon frame=1250 object=Player_1:MordorShelobWeb:0 missing=1
COMBATPARTIALS state frame=1300 object=Player_1:MordorArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=7971 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1300 object=Player_1:MordorSlaughterHouse:0 health=2000.0 max=2000.0 list=SpellBookIndustryMordor remaining=7971 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1300 object=Player_1:MordorArmory:1 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1300 object=PlyrCreeps:MordorArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1300 object=Player_1:SpellRedHouse:3 health=20000.0 max=20000.0 list=SpellBookIndustryMordor remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=285 player=Player_1 button=Command_SpecialPowerHaradCurseWindDemon slot=4 valid=1
CMDTRIGGER cast frame=287 player=Player_1 button=Command_SpellBookHaradAicanaroc slot=11 valid=0
COMBATPARTIALS ready frame=289 button=Command_SpellBookHaradAicanaroc ready=1 readyFrame=282
CMDTRIGGER cast frame=291 player=Player_1 button=Command_SpellBookHaradAicanaroc slot=11 valid=1
COMBATPARTIALS ready frame=294 button=Command_SpecialPowerHaradCurseWindDemon ready=0 readyFrame=11086
COMBATPARTIALS ready frame=294 button=Command_SpellBookHaradAicanaroc ready=0 readyFrame=21892
CMDTRIGGER cast frame=298 player=Player_1 button=Command_SpellBookTheyAreComing slot=4 valid=1
COMBATPARTIALS ready frame=302 button=Command_SpellBookTheyAreComing ready=0 readyFrame=11099
COMBATPARTIALS state frame=304 object=Player_1:WildMineShaft:0 health=2000.0 max=2000.0 list=TheyAreComingTrigger remaining=145 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=304 object=Player_1:WildMineShaft:1 health=2000.0 max=2000.0 list=TheyAreComingTrigger remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=400 object=Player_1:HaradMumakilMatriarch_Summoned:0 pos=[0-9,]+ health=5000.0 max=5000.0 justBuilt=0 contained=5 lifeLeft=2803
SPELLPAYLOADS summon frame=400 object=Player_1:SpellBookWindDemon:0 pos=2600,1300 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=-1
COMBATPARTIALS state frame=500 object=Player_1:WildMineShaft:0 health=2000.0 max=2000.0 list=TheyAreComingTrigger remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=600 object=Player_1:SpellBookWindDemon:0 missing=1
SPELLPAYLOADS height frame=600 object=PlyrCreeps:SpellRedLate:0 height=0.0 health=19916.0
SPELLPAYLOADS height frame=600 object=Player_1:SpellRedLate:0 height=0.0 health=20000.0
SPELLPAYLOADS height frame=600 object=PlyrCreeps:SpellRedLate:1 height=0.0 health=20000.0
CMDTRIGGER cast frame=1340 player=Player_1 button=Command_SpellBookHaradThreatofMordor slot=3 valid=1
COMBATPARTIALS ready frame=1360 button=Command_SpellBookHaradThreatofMordor ready=0 readyFrame=12141
SPELLPAYLOADS buff frame=1360 object=Player_1:SpellRedLate:1 health=20000.0 list=SpellBookMarchToWar remaining=1781 dealt=1.200 taken=0.870 speed=1.000
SPELLPAYLOADS buff frame=1360 object=PlyrCreeps:SpellRedLate:2 health=20000.0 list=SpellBookMarchToWar remaining=-1 dealt=1.000 taken=1.000 speed=1.000
EOF
}
