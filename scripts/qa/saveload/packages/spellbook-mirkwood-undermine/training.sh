lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=MirkwoodSpellBookCommandSet ok=1
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookMirkwoodArrowVolley slot=9 valid=1
TEST powergap-objects frame=262 template=SpellBookMirkwoodArrowVolley count=0 remaining=0
CMDTRIGGER power frame=263 power=SpellBookMirkwoodArrowVolley module=1 ready=0 readyIn=16198 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookMirkwoodArrowVolley slot=9 valid=0
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesFoot:0 health=750.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesFoot:1 health=750.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesFoot:2 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:SpellMinesFoot:0 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesChampion:0 health=125.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesBeast:0 health=437.5 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:SpellMinesHall:0 health=9750.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellMinesFoot:0 health=512.5 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellMinesFoot:1 health=512.5 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellMinesFoot:2 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=Player_1:SpellMinesFoot:0 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellMinesHall:0 health=9512.5 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellMinesFoot:0 health=512.5 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellMinesFoot:1 health=512.5 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellMinesFoot:2 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=Player_1:SpellMinesFoot:0 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellMinesHall:0 health=9512.5 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER book frame=580 set=DwarvesSpellBookCommandSet ok=1
CMDTRIGGER power frame=590 power=SpellBookUndermineErebor module=1 ready=1 readyIn=-340 requirements=1 allowed=1 accepted=0
COMBATPARTIALS state frame=595 object=PlyrCreeps:SpellMinesHall:1 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=595 object=PlyrCreeps:SpellMinesHall:2 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=595 object=PlyrCreeps:SpellMinesHall:3 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=595 object=Player_1:SpellMinesHall:0 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=595 object=Player_1:SpellMinesFoot:1 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=595 object=Player_1:SpellMinesFoot:2 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=600 player=Player_1 button=Command_SpellBookUndermineErebor slot=9 valid=1
MAPWIDE object frame=602 template=DwarvenMineShaftForUndermineNew alive=1 pos=2600,1300 lifeLeft=-1
CMDTRIGGER power frame=603 power=SpellBookUndermineErebor module=1 ready=0 readyIn=16198 requirements=1 allowed=1 accepted=1
MAPWIDE object frame=610 template=DwarvenMineShaftForUndermineNew alive=1 pos=2600,1300 lifeLeft=-1
CMDTRIGGER cast frame=610 player=Player_1 button=Command_SpellBookUndermineErebor slot=9 valid=0
COMBATPARTIALS state frame=640 object=PlyrCreeps:SpellMinesHall:1 health=9770.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=640 object=PlyrCreeps:SpellMinesHall:2 health=9942.5 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=640 object=PlyrCreeps:SpellMinesHall:3 health=10000.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=640 object=Player_1:SpellMinesHall:0 health=10000.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=640 object=Player_1:SpellMinesFoot:1 health=1000.0 max=1000.0 list=UndermineLeadership remaining=52 dealt=1.150 taken=0.860
COMBATPARTIALS state frame=640 object=Player_1:SpellMinesFoot:2 health=1000.0 max=1000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
MAPWIDE object frame=676 template=DwarvenMineShaftForUndermineNew alive=1 pos=2600,1300 lifeLeft=-1
MAPWIDE object frame=680 template=DwarvenMineShaftForUndermineNew alive=1 pos=2600,1300 lifeLeft=-1
MAPWIDE object frame=700 template=DwarvenMineShaftForUndermineNew alive=1 pos=2600,1300 lifeLeft=-1
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellMinesHall:1 health=9770.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellMinesHall:2 health=9942.5 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=PlyrCreeps:SpellMinesHall:3 health=10000.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=Player_1:SpellMinesHall:0 health=10000.0 max=10000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=760 object=Player_1:SpellMinesFoot:1 health=1000.0 max=1000.0 list=UndermineLeadership remaining=52 dealt=1.150 taken=0.860
COMBATPARTIALS state frame=760 object=Player_1:SpellMinesFoot:2 health=1000.0 max=1000.0 list=UndermineLeadership remaining=-1 dealt=1.000 taken=1.000
TEST list 760 Player_1 DwarvenMineShaftForUndermineNew 0 id=1081 pos=2600.0,1300.0 structure=1 selectable=1 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 0 id=1082 pos=2631.8,1331.8 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UndermineShield 0 id=1083 pos=2642.3,1315.3 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 1 id=1084 pos=2644.8,1296.1 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UndermineShield 1 id=1085 pos=2615.3,1342.3 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 2 id=1086 pos=2596.1,1344.8 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 3 id=1087 pos=2568.2,1268.2 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UndermineShield 2 id=1088 pos=2557.7,1284.7 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 4 id=1089 pos=2555.2,1303.9 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UndermineShield 3 id=1090 pos=2584.7,1257.7 structure=0 selectable=0 drawable=1
TEST list 760 Player_1 DwarvenVW_UnderminePike 5 id=1091 pos=2603.9,1255.2 structure=0 selectable=0 drawable=1
LINES
}

check() {
    grep -Fq 'Command_SpellBookUndermineErebor' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/;s/^TEST list ([0-9]+) .*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
