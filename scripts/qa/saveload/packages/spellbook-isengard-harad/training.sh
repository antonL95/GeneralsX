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
COMBATPARTIALS state frame=620 object=PlyrCreeps:MordorMountainTroll:0 health=1900.0 max=2500.0 list=SunFlareTrollToStone remaining=587 dealt=1.000 taken=0.250
COMBATPARTIALS state frame=620 object=PlyrCreeps:GoblinFighter:0 health=1.0 max=50.0 list=SunFlareTrollToStone remaining=-1 dealt=1.000 taken=1.000
TEST weather frame=1195 state=4 end=1201
TEST weather frame=1210 state=0 end=0
MAPWIDE object frame=1210 template=SunflareSunbeam alive=0
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1292 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:1 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=1292 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchMill:2 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=Player_1:SpellScorchMill:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1400 object=PlyrCreeps:SpellScorchHall:0 health=10000.0 max=10000.0 list=SpellBookIsenDevastation remaining=-1 dealt=1.000 taken=1.000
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
