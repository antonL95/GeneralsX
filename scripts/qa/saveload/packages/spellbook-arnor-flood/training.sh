lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=ArnorSpellBookCommandSet ok=1
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:SpellFloodHall:1 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:SpellFloodKeep:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookBruinenFlood slot=11 valid=1
TEST powergap-objects frame=262 template=SpellBookFlood count=1 remaining=299
TEST powergap-objects frame=262 template=FloodHorse count=7 remaining=0
CMDTRIGGER power frame=263 power=SpellBookBruinenFlood module=1 ready=0 readyIn=21598 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookBruinenFlood slot=11 valid=0
TEST powergap-objects frame=300 template=SpellBookFlood count=1 remaining=261
TEST powergap-objects frame=300 template=FloodHorse count=7 remaining=0
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellFloodHall:1 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellFloodKeep:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=PlyrCreeps:SpellFloodHall:0 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=PlyrCreeps:SpellFloodHall:1 health=9000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=PlyrCreeps:SpellFloodKeep:0 health=9650.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=330 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:SpellFloodHall:0 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:SpellFloodHall:1 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:SpellFloodKeep:0 health=9440.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
TEST powergap-objects frame=400 template=SpellBookFlood count=1 remaining=161
TEST powergap-objects frame=400 template=FloodHorse count=1 remaining=0
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellFloodHall:0 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellFloodHall:1 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:SpellFloodKeep:0 health=9440.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
TEST powergap-objects frame=560 template=SpellBookFlood count=1 remaining=1
TEST powergap-objects frame=560 template=FloodHorse count=0 remaining=0
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellFloodHall:0 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellFloodHall:1 health=8600.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellFloodHall:2 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellFloodKeep:0 health=9440.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellFloodHall:0 health=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellFloodFoot:0 health=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
LINES
}

check() {
    grep -Fq 'Command_SpellBookBruinenFlood' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
