lines() {
    cat <<'LINES'
CMDTRIGGER power frame=284 power=SpellBookMusterRohirrim module=1 ready=1
CMDTRIGGER cast frame=287 player=Player_1 button=Command_SpellBookMusterRohirrim slot=3 valid=0
CMDTRIGGER cast frame=288 player=Player_1 button=Command_SpellBookMusterRohirrim slot=3 valid=1
CMDTRIGGER power frame=292 power=SpellBookMusterRohirrim module=1 ready=0 readyIn=5397 requirements=1 allowed=1 accepted=1
SPELLPAYLOADS buff frame=294 object=Player_1:RohanPeasantHorde:0 health=1.0 list=SpellBookMusterChangeModifier remaining=115 
SPELLPAYLOADS buff frame=294 object=Player_1:RohanPeasantHorde:1 health=1.0 list=SpellBookMusterChangeModifier remaining=-1 
SPELLPAYLOADS buff frame=294 object=PlyrCreeps:RohanPeasantHorde:0 health=1.0 list=SpellBookMusterChangeModifier remaining=-1 
SPELLPAYLOADS buff frame=294 object=Player_1:EdrFieldBand:0 health=10000.0 list=SpellBookMusterChangeModifier remaining=-1 
TEST check-upgrade frame=294 found=1
TEST check-upgrade frame=295 found=0
TEST check-upgrade frame=296 found=0
CMDTRIGGER cast frame=298 player=Player_1 button=Command_SpellBookLorienElvenWood slot=6 valid=0
CMDTRIGGER cast frame=300 player=Player_1 button=Command_SpellBookLorienElvenWood slot=6 valid=1
CMDTRIGGER power frame=304 power=SpellBookElvenWood module=1 ready=0 readyIn=10797 requirements=1 allowed=1 accepted=1
TEST powergap-objects frame=305 template=ElvenHuornSummonEgg count=1 remaining=0
TEST powergap-objects frame=350 template=ElvenHuorn count=0 remaining=0
TEST powergap-objects frame=370 template=ElvenHuorn count=1 remaining=0
SPELLPAYLOADS summon frame=370 object=Player_1:ElvenHuorn:0 pos=2920,750 health=2500.0 
TEST powergap-objects frame=375 template=ElvenHuorn count=0 remaining=0
CMDTRIGGER cast frame=396 player=Player_1 button=Command_SpellBookElvenWoodAdamant slot=9 valid=1
CMDTRIGGER power frame=400 power=SpellBookAdamantWood module=1 ready=0 readyIn=16197 requirements=1 allowed=1 accepted=1
MAPWIDE object frame=401 template=ElvenGroveAdamant alive=1 pos=2851,300 lifeLeft=1796
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldFoot:0 health=5600.0 list=LorienAdamantTroopBuff remaining=88 dealt=1.000 taken=0.500 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldFoot:1 health=5000.0 list=LorienAdamantTroopBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldRider:0 health=10000.0 list=LorienAdamantTroopBuff remaining=88 dealt=1.000 taken=0.500 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldChampion:0 health=5600.0 list=LorienAdamantTroopBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldBeast:0 health=5600.0 list=LorienAdamantTroopBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldEngine:0 health=10000.0 list=LorienAdamantTroopBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldHall:0 health=6500.0 list=LorienAdamantStructureBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=460 object=Player_1:EdrFieldShell:0 health=6500.0 list=LorienAdamantStructureBuff remaining=88 dealt=1.000 taken=0.670 
SPELLPAYLOADS buff frame=460 object=PlyrCreeps:EdrFieldFoot:0 health=5000.0 list=LorienAdamantTroopBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=550 object=Player_1:EdrFieldFoot:0 health=6200.0 list=LorienAdamantTroopBuff remaining=58 dealt=1.000 taken=0.500 
SPELLPAYLOADS buff frame=550 object=Player_1:EdrFieldHall:0 health=8000.0 list=LorienAdamantStructureBuff remaining=-1 dealt=1.000 taken=1.000 
SPELLPAYLOADS buff frame=550 object=Player_1:EdrFieldShell:0 health=8000.0 list=LorienAdamantStructureBuff remaining=58 dealt=1.000 taken=0.670 
TEST powergap-objects frame=566 template=ElvenGroveAdamant count=0 remaining=0
CMDTRIGGER cast frame=606 player=Player_1 button=Command_SpellGoats slot=6 valid=1
CMDTRIGGER power frame=610 power=SpellBookSendintheGoats module=1 ready=0 readyIn=10797 requirements=1 allowed=1 accepted=1
TEST powergap-objects frame=610 template=SummonGoat count=10 remaining=0
TEST powergap-objects frame=640 template=SummonGoat count=20 remaining=0
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldTarget:0 health=9844.0 
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldTarget:1 health=9808.0 
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldTarget:2 health=10000.0 
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldTarget:3 health=10000.0 
SPELLPAYLOADS buff frame=760 object=Player_1:EdrFieldTarget:0 health=10000.0 
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldHall:0 health=9928.0 
SPELLPAYLOADS buff frame=760 object=PlyrCreeps:EdrFieldHall:1 health=9904.0 
TEST powergap-objects frame=780 template=AdamantWoodFern count=9 remaining=0
TEST powergap-objects frame=780 template=AdamantWoodThicket count=9 remaining=0
TEST powergap-objects frame=780 template=AdamantWoodFlower count=9 remaining=0
TEST powergap-objects frame=940 template=SpellBookSendintheGoats count=0 remaining=0
CMDTRIGGER cast frame=946 player=Player_1 button=Command_SpellBookDwarvesFullyArmedandFilthy slot=5 valid=1
TEST check-upgrade frame=1020 found=1
TEST check-upgrade frame=1021 found=0
MAPWIDE count frame=1050 template=EdrFieldFoot count=0 
MAPWIDE count frame=1050 template=EdrFieldHall count=0 
MAPWIDE count frame=1050 template=EdrFieldShell count=0 
MAPWIDE count frame=1050 template=EdrFieldBand count=0 
MAPWIDE count frame=1050 template=EdrFieldRider count=0 
MAPWIDE count frame=1050 template=EdrFieldChampion count=0 
MAPWIDE count frame=1050 template=EdrFieldBeast count=0 
MAPWIDE count frame=1050 template=EdrFieldEngine count=0 
MAPWIDE count frame=1050 template=EdrFieldTarget count=0 
MAPWIDE count frame=1050 template=EdrFieldBystander count=0 
MAPWIDE count frame=1050 template=RohanPeasantHorde count=0 
MAPWIDE count frame=1050 template=RohanPeasant count=0 
MAPWIDE count frame=1050 template=DaleGuardHorde count=0 
MAPWIDE count frame=1050 template=ElvenHuorn count=0 
TEST powergap-objects frame=1050 template=AdamantWoodFern count=0 remaining=0
TEST powergap-objects frame=1050 template=AdamantWoodThicket count=0 remaining=0
TEST powergap-objects frame=1050 template=AdamantWoodFlower count=0 remaining=0
LINES
}

check() {
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        grep -Fq -- "$line" "$log" || {
            printf 'Missing in %s: %s\n' "$phase" "$line" >&2
            return 1
        }
    done
}
