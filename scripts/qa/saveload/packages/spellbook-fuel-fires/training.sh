lines() {
    cat <<'LINES'
BUTTONTRIGGER book frame=255 power=SpellBookFueltheFires module=1 unlocked=0 accepted=0 granted=0 points=150
BUTTONTRIGGER points frame=255 points=0
BUTTONTRIGGER buy frame=256 button=Command_PurchaseSpellFueltheFires slot=0 purchases=1 casts=1
BUTTONTRIGGER book frame=259 power=SpellBookFueltheFires module=1 unlocked=0 accepted=0 granted=0 points=0
BUTTONTRIGGER player-upgrade frame=259 upgrade=Upgrade_GrantFueltheFires complete=0
BUTTONTRIGGER points frame=262 points=20
BUTTONTRIGGER buy frame=265 button=Command_PurchaseSpellFueltheFires slot=0 purchases=1 casts=1
BUTTONTRIGGER book frame=268 power=SpellBookFueltheFires module=1 unlocked=1 accepted=1 granted=1 points=5
BUTTONTRIGGER player-upgrade frame=268 upgrade=Upgrade_GrantFueltheFires complete=1
BUTTONTRIGGER points frame=268 points=0
SPELLPAYLOADS buff frame=268 object=Player_1:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=89 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=PlyrCreeps:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:FuelFiresHall:0 health=10000.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=57 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:FuelFiresHall:0 health=10000.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=340 object=Player_1:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=77 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=340 object=PlyrCreeps:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=340 object=Player_1:FuelFiresHall:0 health=10000.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=77 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=PlyrCreeps:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=400 object=Player_1:FuelFiresHall:0 health=10000.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
BUTTONTRIGGER buy frame=600 button=Command_PurchaseSpellFueltheFires slot=0 purchases=1 casts=1
BUTTONTRIGGER book frame=603 power=SpellBookFueltheFires module=1 unlocked=1 accepted=1 granted=1 points=0
BUTTONTRIGGER points frame=603 points=0
SPELLPAYLOADS buff frame=1400 object=Player_1:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=37 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1400 object=PlyrCreeps:IsengardLumberMill:0 health=1500.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1400 object=Player_1:FuelFiresHall:0 health=10000.0 list=SpellBookFueltheFires remaining=-1 dealt=1.000 taken=1.000 speed=1.000
LINES
}

check() {
    grep -Fq 'Command_PurchaseSpellFueltheFires' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
