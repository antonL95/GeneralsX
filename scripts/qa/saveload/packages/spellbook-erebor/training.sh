lines() {
    cat <<'LINES'
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookRebuildDwarves slot=0 valid=1
COMBATPARTIALS state frame=262 object=Player_1:SpellEreborHall:0 health=8000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=Player_1:SpellEreborHall:1 health=5000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=PlyrCreeps:SpellEreborHall:0 health=5000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=262 object=Player_1:SpellEreborFoot:0 health=500.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER power frame=263 power=SpellBookRebuildErebor module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookRebuildDwarves slot=0 valid=0
CMDTRIGGER cast frame=280 player=Player_1 button=Command_SpellBookHornofErebor slot=2 valid=1
CMDTRIGGER power frame=283 power=SpellBookRallyingCallErebor module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborFoot:1 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=1791 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborFoot:2 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborRider:0 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=1791 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborChampion:0 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborBeast:0 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=290 object=Player_1:SpellEreborEngine:0 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=290 object=PlyrCreeps:SpellEreborFoot:0 health=1000.0 max=1000.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=295 player=Player_1 button=Command_SpellBookHornofErebor slot=2 valid=0
CMDTRIGGER cast frame=400 player=Player_1 button=Command_SpellBookRavens slot=1 valid=1
MAPWIDE object frame=402 template=DwarvenRavenCloud alive=1 pos=1900,1900 lifeLeft=2699
CMDTRIGGER power frame=403 power=SpellBookRavens module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborFoot:3 health=1000.0 max=1000.0 list=RavensOfErebor remaining=87 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborFoot:4 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborChampion:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborBeast:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=87 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborKeep:0 health=10000.0 max=10000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellEreborFoot:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborHall:2 health=10000.0 max=10000.0 list=RavensOfEreborStructures remaining=87 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborKeep:0 health=10000.0 max=10000.0 list=RavensOfEreborStructures remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborFoot:3 health=1000.0 max=1000.0 list=RavensOfEreborStructures remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellEreborHall:2 health=10000.0 max=10000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=410 player=Player_1 button=Command_SpellBookRavens slot=1 valid=0
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborFoot:3 health=1000.0 max=1000.0 list=RavensOfErebor remaining=72 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborFoot:4 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborChampion:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborBeast:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=72 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborKeep:0 health=10000.0 max=10000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=PlyrCreeps:SpellEreborFoot:1 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborHall:2 health=10000.0 max=10000.0 list=RavensOfEreborStructures remaining=72 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborKeep:0 health=10000.0 max=10000.0 list=RavensOfEreborStructures remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborFoot:3 health=1000.0 max=1000.0 list=RavensOfEreborStructures remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=480 object=Player_1:SpellEreborHall:2 health=10000.0 max=10000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=500 player=Player_1 button=Command_SpellBookVowOfVengeance slot=4 valid=1
MAPWIDE object frame=502 template=VowOfVengeancePing alive=1 pos=2600,1900 lifeLeft=7199
CMDTRIGGER power frame=503 power=SpellBookVowOfVengeance module=1 ready=0 readyIn=10798 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborFoot:2 health=1000.0 max=1000.0 list=VowOfVengeance remaining=87 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborRider:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=87 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborBeast:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=87 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborChampion:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborHall:1 health=10000.0 max=10000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=505 object=Player_1:SpellEreborFoot:5 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborFoot:3 health=1000.0 max=1000.0 list=VowOfVengeance remaining=87 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=505 object=PlyrCreeps:SpellEreborFoot:4 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=510 player=Player_1 button=Command_SpellBookVowOfVengeance slot=4 valid=0
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborFoot:2 health=1000.0 max=1000.0 list=VowOfVengeance remaining=62 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborRider:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=62 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborBeast:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=62 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborChampion:0 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborHall:1 health=10000.0 max=10000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=590 object=Player_1:SpellEreborFoot:5 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborFoot:3 health=1000.0 max=1000.0 list=VowOfVengeance remaining=62 dealt=1.000 taken=2.000
COMBATPARTIALS state frame=590 object=PlyrCreeps:SpellEreborFoot:4 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER book frame=600 set=RohanSpellBookCommandSet ok=1
CMDTRIGGER cast frame=610 player=Player_1 button=Command_SpellBookRohanRebuild slot=2 valid=1
COMBATPARTIALS state frame=612 object=Player_1:SpellEreborHall:0 health=6000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=612 object=Player_1:SpellEreborHall:1 health=3000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=612 object=PlyrCreeps:SpellEreborHall:0 health=4000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=612 object=Player_1:SpellEreborFoot:0 health=500.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER power frame=613 power=SpellBookRohanRebuild module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=620 player=Player_1 button=Command_SpellBookRohanRebuild slot=2 valid=0
MAPWIDE object frame=800 template=DwarvenRavenCloud alive=0
MAPWIDE object frame=800 template=VowOfVengeancePing alive=0
COMBATPARTIALS state frame=800 object=Player_1:SpellEreborFoot:3 health=1000.0 max=1000.0 list=RavensOfErebor remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=800 object=PlyrCreeps:SpellEreborFoot:2 health=1000.0 max=1000.0 list=VowOfVengeance remaining=-1 dealt=1.000 taken=1.000
MAPWIDE count frame=960 template=SpellEreborFoot count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborRider count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborChampion count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborBeast count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborEngine count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborHall count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=960 template=SpellEreborKeep count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborFoot:3 health=1000.0 list=RavensOfErebor remaining=80 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborBeast:1 health=1000.0 list=RavensOfErebor remaining=80 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborSiege:0 health=1000.0 list=RavensOfErebor remaining=80 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborEngine:1 health=1000.0 list=RavensOfErebor remaining=80 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborHall:2 health=10000.0 list=RavensOfEreborStructures remaining=80 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=412 object=Player_1:SpellEreborHall:3 health=10000.0 list=RavensOfEreborStructures remaining=-1 dealt=1.000 taken=1.000 speed=1.000
MAPWIDE count frame=960 template=SpellEreborSiege count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
LINES
}

factors() {
    while read -r frame template rate xp production recharge lists; do
        covers "$frame" || continue
        grep -Eq "^TEST mods $frame object id=[0-9]+\($template\) .* rof=$rate .* xp=$xp production=$production recharge=$recharge .* lists=\[$lists" "$log" || {
            printf 'Missing in %s: factors of %s at %s\n' "$phase" "$template" "$frame" >&2
            return 1
        }
    done <<'ACTORS'
420 SpellEreborFoot 1.150 1.000 1.150 1.150 RavensOfErebor\(
421 SpellEreborBeast 1.150 1.000 1.150 1.150 RavensOfErebor\(
422 SpellEreborSiege 1.150 1.000 1.150 1.150 RavensOfErebor\(
423 SpellEreborEngine 1.150 1.000 1.150 1.150 RavensOfErebor\(
424 SpellEreborHall 1.150 1.000 1.150 1.150 RavensOfEreborStructures\(
425 SpellEreborHall 1.000 1.000 1.000 1.000 \]
426 SpellEreborFoot 1.000 1.000 1.000 1.000 \]
520 SpellEreborFoot 1.000 0.000 1.000 1.000 VowOfVengeance\(
521 SpellEreborFoot 1.000 1.000 1.000 1.000 \]
ACTORS
}

check() {
    grep -Fq 'Command_SpellBookRebuildDwarves' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done || return 1
    factors
}
