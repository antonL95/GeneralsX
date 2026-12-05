check() {
    grep -Fq 'Command_SpellBookGondorRebuild' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            expect "$line" > /dev/null || return 1
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookGondorRebuild ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookIthilienGarden ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookSpawnTrebuchet ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookDolAmrothAllies ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookSpawnElessar ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookGondorRebuild valid=1
COMBATPARTIALS cast frame=262 button=Command_SpellBookIthilienGarden valid=1
COMBATPARTIALS cast frame=264 button=Command_SpellBookSpawnTrebuchet valid=0
COMBATPARTIALS ready frame=265 button=Command_SpellBookSpawnTrebuchet ready=1 readyFrame=250
COMBATPARTIALS cast frame=269 button=Command_SpellBookSpawnTrebuchet valid=1
COMBATPARTIALS cast frame=270 button=Command_SpellBookDolAmrothAllies valid=0
COMBATPARTIALS state frame=270 object=Player_1:SpellGondorHouse:0 health=4000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=270 object=Player_1:SpellGondorHouse:1 health=4000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=270 object=Player_1:SpellGondorHouse:2 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=270 object=PlyrCreeps:SpellGondorHouse:0 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=270 object=Player_1:SpellGondorFoot:0 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS ready frame=271 button=Command_SpellBookDolAmrothAllies ready=1 readyFrame=250
COMBATPARTIALS cast frame=274 button=Command_SpellBookDolAmrothAllies valid=1
COMBATPARTIALS cast frame=275 button=Command_SpellBookSpawnElessar valid=0
COMBATPARTIALS ready frame=276 button=Command_SpellBookSpawnElessar ready=1 readyFrame=250
SPELLPAYLOADS summon frame=276 object=Player_1:IthilienGarden:0 pos=2601,1300 health=999999.0 max=999999.0 justBuilt=0 contained=-1 lifeLeft=8987
SPELLPAYLOADS summon frame=276 object=Player_1:GondorGardenRanger_Summoned:4 pos=2576,1402 health=250.0 max=250.0 justBuilt=0 contained=-1 lifeLeft=8987
SPELLPAYLOADS summon frame=276 object=Player_1:GondorGardenRanger_Summoned:5 missing=1
COMBATPARTIALS cast frame=277 button=Command_SpellBookSpawnElessar valid=1
COMBATPARTIALS ready frame=280 button=Command_SpellBookGondorRebuild ready=0 readyFrame=5661
COMBATPARTIALS ready frame=280 button=Command_SpellBookIthilienGarden ready=0 readyFrame=11063
COMBATPARTIALS ready frame=280 button=Command_SpellBookSpawnTrebuchet ready=0 readyFrame=11070
COMBATPARTIALS ready frame=280 button=Command_SpellBookDolAmrothAllies ready=0 readyFrame=16475
COMBATPARTIALS ready frame=280 button=Command_SpellBookSpawnElessar ready=0 readyFrame=21878
SPELLPAYLOADS summon frame=290 object=Player_1:DolAmrothCitadel:0 pos=1500,1300 health=5000.0 max=5000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=320 object=Player_1:GondorBigTrebuchet_Summoned:0 missing=1
SPELLPAYLOADS summon frame=340 object=Player_1:DolAmrothCitadel:0 pos=1500,1300 health=5000.0 max=5000.0 justBuilt=1 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:GondorBigTrebuchet_Summoned:0 pos=2400,2300 health=4000.0 max=4000.0 justBuilt=0 contained=-1 lifeLeft=2091
SPELLPAYLOADS summon frame=340 object=Player_1:GondorElessar:0 pos=2400,1900 health=3000.0 max=3000.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=340 object=Player_1:GondorKingsGuard_Summoned:3 pos=2400,1870 health=2400.0 max=2400.0 justBuilt=0 contained=-1 lifeLeft=3599
SPELLPAYLOADS summon frame=340 object=Player_1:GondorKingsGuard_Summoned:4 missing=1
SPELLPAYLOADS summon frame=340 object=Player_1:GondorElessarSpawnBuff:0 pos=2400,1900 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=29
SPELLPAYLOADS summon frame=360 object=Player_1:DolAmrothCitadel:0 pos=1500,1300 health=5000.0 max=5000.0 justBuilt=0 contained=-1 lifeLeft=-1
SPELLPAYLOADS summon frame=420 object=Player_1:GondorElessarSpawnBuff:0 missing=1
COMBATPARTIALS state frame=600 object=Player_1:SpellGondorFoot:1 health=5000.0 max=5000.0 list=IthilienGondorBuff remaining=54 dealt=1.500 taken=1.000
COMBATPARTIALS state frame=600 object=Player_1:SpellGondorFoot:2 health=5000.0 max=5000.0 list=IthilienGondorBuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=600 object=Player_1:SpellGondorBeast:0 health=5000.0 max=5000.0 list=IthilienGondorBuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=600 object=Player_1:SpellGondorChampion:0 health=5000.0 max=5000.0 list=IthilienGondorBuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=600 object=PlyrCreeps:SpellGondorFoot:0 health=2900.0 max=5000.0 list=IthilienGondorBuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=Player_1:SpellGondorHouse:0 health=4000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=Player_1:SpellGondorHouse:1 health=4000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=Player_1:SpellGondorHouse:2 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=PlyrCreeps:SpellGondorHouse:0 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=Player_1:SpellGondorFoot:0 health=1000.0 max=5000.0 list=SpellBookBuildingHeal remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=1300 object=Player_1:GondorBigTrebuchet_Summoned:0 pos=2400,2300 health=4000.0 max=4000.0 justBuilt=0 contained=-1 lifeLeft=1131
EOF
}
