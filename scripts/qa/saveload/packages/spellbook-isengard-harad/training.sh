lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=IsengardSpellBookCommandSet ok=1
TEST frame 252: cash Player_1 + = 100000
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookDevastation slot=4 valid=1
TEST frame 262: cash Player_1 + = 101300
MAPWIDE object frame=262 template=SpellBookIsenDevastationCompromiseWeapon alive=1 pos=1900,1300 lifeLeft=-1
COMBATPARTIALS state frame=262 object=PlyrCreeps:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=PlyrCreeps:SpellScorchMill:1 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=PlyrCreeps:SpellScorchMill:2 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=Player_1:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=PlyrCreeps:SpellScorchHall:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER power frame=263 power=SpellBookDevastation module=1 ready=0 readyIn=10798 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookDevastation slot=4 valid=0
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1312 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellScorchMill:1 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1312 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellScorchMill:2 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellScorchHall:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=330 object=PlyrCreeps:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1342 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=330 object=PlyrCreeps:SpellScorchMill:1 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1342 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=330 object=PlyrCreeps:SpellScorchMill:2 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=330 object=Player_1:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=330 object=PlyrCreeps:SpellScorchHall:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER book frame=580 set=AngmarSpellBookCommandSet ok=1
CMDTRIGGER power frame=590 power=SpellBookHaradSunstroke module=1 ready=1 readyIn=-340 requirements=1 allowed=1 accepted=0
TEST weather frame=598 state=0 end=0
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellScorchFoot:0 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellScorchFoot:1 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellScorchFoot:2 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=Player_1:SpellScorchHall:0 health=10000.0 max=10000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellScorchChampion:0 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:MordorMountainTroll:0 health=2500.0 max=2500.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:GoblinFighter:0 health=50.0 max=50.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=600 player=Player_1 button=Command_SpellBookHaradBurningSands slot=10 valid=1
TEST weather frame=602 state=4 end=1201
MAPWIDE object frame=602 template=SunflareSunbeam alive=1 pos=2600,1300 lifeLeft=599
CMDTRIGGER power frame=603 power=SpellBookHaradSunstroke module=1 ready=0 readyIn=21598 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=604 object=PlyrCreeps:SpellScorchFoot:0 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=PlyrCreeps:SpellScorchFoot:1 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=PlyrCreeps:SpellScorchFoot:2 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=Player_1:SpellScorchHall:0 health=10000.0 max=10000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=PlyrCreeps:SpellScorchChampion:0 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=PlyrCreeps:MordorMountainTroll:0 health=2500.0 max=2500.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=604 object=PlyrCreeps:GoblinFighter:0 health=50.0 max=50.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=610 player=Player_1 button=Command_SpellBookHaradBurningSands slot=10 valid=0
COMBATPARTIALS state frame=620 object=PlyrCreeps:SpellScorchFoot:0 health=1000.0 max=1000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=620 object=Player_1:SpellScorchHall:0 health=7000.0 max=10000.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=620 object=PlyrCreeps:MordorMountainTroll:0 health=2476.0 max=2500.0 list=SunFlareTrollToStone remaining=587 dealt=1.000 taken=0.010
COMBATPARTIALS state frame=620 object=PlyrCreeps:GoblinFighter:0 health=1.0 max=50.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
TEST weather frame=1195 state=4 end=1201
TEST weather frame=1210 state=0 end=0
MAPWIDE object frame=1210 template=SunflareSunbeam alive=0
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1292 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:1 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1292 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:2 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=Player_1:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchHall:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER book frame=640 set=IsengardSpellBookCommandSet ok=1
COMBATPARTIALS ready frame=643 button=Command_SpellBookFellStorm ready=1 readyFrame=640
COMBATPARTIALS ready frame=643 button=Command_SpellBookLonghouse ready=1 readyFrame=640
CMDTRIGGER cast frame=645 player=Player_1 button=Command_SpellBookFellStorm slot=10 valid=1
CMDTRIGGER cast frame=650 player=Player_1 button=Command_SpellBookLonghouse slot=9 valid=1
COMBATPARTIALS state frame=650 object=PlyrCreeps:SpellStormHall:0 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=650 object=PlyrCreeps:SpellStormHall:1 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=650 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=650 object=Player_1:SpellStormHall:0 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=650 object=PlyrCreeps:SpellStormFoot:0 health=1000.0 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS ready frame=652 button=Command_SpellBookLonghouse ready=0 readyFrame=16851
CMDTRIGGER cast frame=655 player=Player_1 button=Command_SpellBookLonghouse slot=9 valid=0
COMBATPARTIALS ready frame=660 button=Command_SpellBookFellStorm ready=0 readyFrame=22246
COMBATPARTIALS ready frame=660 button=Command_SpellBookLonghouse ready=0 readyFrame=16851
CMDTRIGGER book frame=665 set=WildSpellBookCommandSet ok=1
CMDTRIGGER cast frame=670 player=Player_1 button=Command_SpellBookAwakenWyrm slot=7 valid=0
COMBATPARTIALS ready frame=672 button=Command_SpellBookAwakenWyrm ready=1 readyFrame=640
CMDTRIGGER cast frame=675 player=Player_1 button=Command_SpellBookAwakenWyrm slot=7 valid=1
CMDTRIGGER cast frame=677 player=Player_1 button=Command_SpellBookWatcherAlly slot=9 valid=0
COMBATPARTIALS ready frame=678 button=Command_SpellBookWatcherAlly ready=1 readyFrame=640
CMDTRIGGER cast frame=680 player=Player_1 button=Command_SpellBookWatcherAlly slot=9 valid=1
COMBATPARTIALS state frame=680 object=PlyrCreeps:SpellStormHall:0 health=8500.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=680 object=PlyrCreeps:SpellStormHall:1 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=680 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=680 object=Player_1:SpellStormHall:0 health=8500.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=680 object=PlyrCreeps:SpellStormFoot:0 health=925.0 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS ready frame=684 button=Command_SpellBookAwakenWyrm ready=0 readyFrame=16876
COMBATPARTIALS ready frame=684 button=Command_SpellBookWatcherAlly ready=0 readyFrame=16881
COMBATPARTIALS state frame=700 object=PlyrCreeps:SpellStormHall:0 health=8500.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=700 object=PlyrCreeps:SpellStormHall:1 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=700 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=700 object=Player_1:SpellStormHall:0 health=8500.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=700 object=PlyrCreeps:SpellStormFoot:0 health=925.0 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=700 object=Player_1:Buildmeanarmystructure:0 pos=2200,700 health=2500.0 max=2500.0 justBuilt=1 contained=-1 lifeLeft=8952
SPELLPAYLOADS summon frame=700 object=Player_1:WatcherCaldera:0 pos=1500,1250 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=642
COMBATPARTIALS state frame=720 object=PlyrCreeps:SpellStormHall:0 health=7000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=720 object=PlyrCreeps:SpellStormHall:1 health=8500.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=720 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=720 object=Player_1:SpellStormHall:0 health=7000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=720 object=PlyrCreeps:SpellStormFoot:0 health=850.0 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellStormHall:0 health=5750.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=Player_1:SpellStormHall:0 health=5750.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellStormFoot:0 health=787.5 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=760 object=Player_1:Buildmeanarmystructure:0 pos=2200,700 health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=8892
SPELLPAYLOADS summon frame=760 object=Player_1:Wyrm:0 pos=1500,2545 health=7500.0 max=7500.0 justBuilt=1 contained=-1 lifeLeft=1747
SPELLPAYLOADS summon frame=760 object=Player_1:WildWyrmTunnel:0 pos=1500,2545 health=2000.0 max=2000.0 justBuilt=1 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=760 object=Player_1:WatcherHead:0 pos=1500,1250 health=5000.0 max=5000.0 justBuilt=0 contained=0 lifeLeft=546
SPELLPAYLOADS summon frame=760 object=Player_1:WatcherCaldera:0 pos=1500,1250 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=582
SPELLPAYLOADS summon frame=760 object=Player_1:WatcherHittingArm:7 pos=1500,1250 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=546
SPELLPAYLOADS summon frame=760 object=Player_1:WatcherHittingArm:8 missing=1
SPELLPAYLOADS summon frame=800 object=Player_1:Buildmeanarmystructure:0 pos=2200,700 health=2500.0 max=2500.0 justBuilt=0 contained=-1 lifeLeft=8852
SPELLPAYLOADS summon frame=800 object=Player_1:Wyrm:0 pos=1500,2545 health=7500.0 max=7500.0 justBuilt=0 contained=-1 lifeLeft=1707
SPELLPAYLOADS summon frame=800 object=Player_1:WildWyrmTunnel:0 pos=1500,2545 health=2000.0 max=2000.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=800 object=Player_1:WatcherHead:0 pos=1500,1250 health=5000.0 max=5000.0 justBuilt=0 contained=0 lifeLeft=506
SPELLPAYLOADS summon frame=800 object=Player_1:WatcherCaldera:0 pos=1500,1250 health=1.0 max=1.0 justBuilt=0 contained=-1 lifeLeft=542
SPELLPAYLOADS summon frame=800 object=Player_1:WatcherHittingArm:7 pos=1500,1250 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=506
COMBATPARTIALS state frame=900 object=PlyrCreeps:SpellStormHall:0 health=5750.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=PlyrCreeps:SpellStormHall:2 health=10000.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=Player_1:SpellStormHall:0 health=5750.0 max=10000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=900 object=PlyrCreeps:SpellStormFoot:0 health=787.5 max=1000.0 list=SpellBookDarkness remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=1380 object=Player_1:WatcherHead:0 missing=1
LINES
}

check() {
    grep -Fq 'Command_SpellBookHaradBurningSands' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/;s/^TEST list ([0-9]+) .*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
