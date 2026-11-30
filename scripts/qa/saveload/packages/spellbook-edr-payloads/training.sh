lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=RohanSpellBookCommandSet ok=1
CMDTRIGGER power frame=256 power=SpellBookWestfoldHorn module=1 ready=1 readyIn=-6 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookWestfoldHorn slot=4 valid=1
CMDTRIGGER power frame=263 power=SpellBookWestfoldHorn module=1 ready=0 readyIn=10798 requirements=1 allowed=1 accepted=1
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrFoot:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=1793 dealt=1.500 taken=0.670 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrFoot:1 health=1000.0 list=SpellBookWestfoldHornModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrRider:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=1793 dealt=1.500 taken=0.670 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrChampion:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrBeast:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=Player_1:SpellEdrEngine:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=268 object=PlyrCreeps:SpellEdrFoot:0 health=1000.0 list=SpellBookWestfoldHornModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookWestfoldHorn slot=4 valid=0
CMDTRIGGER book frame=300 set=DwarvesSpellBookCommandSet ok=1
CMDTRIGGER power frame=302 power=SpellBookFullyArmed module=1 ready=1 readyIn=-52 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=305 player=Player_1 button=Command_SpellBookDwarvesFullyArmedandFilthy slot=5 valid=0
CMDTRIGGER power frame=308 power=SpellBookFullyArmed module=1 ready=1 readyIn=-58 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=330 player=Player_1 button=Command_SpellBookDwarvesFullyArmedandFilthy slot=5 valid=1
CMDTRIGGER power frame=333 power=SpellBookFullyArmed module=1 ready=0 readyIn=10798 requirements=1 allowed=1 accepted=1
TEST powergap-objects frame=333 template=SpellBookFullyArmedCaster count=1 remaining=0
TEST check-upgrade frame=334 found=0
CMDTRIGGER cast frame=335 player=Player_1 button=Command_SpellBookDwarvesFullyArmedandFilthy slot=5 valid=0
TEST check-upgrade frame=390 found=1
TEST check-upgrade frame=391 found=0
TEST check-upgrade frame=392 found=0
TEST check-upgrade frame=393 found=0
TEST check-upgrade frame=394 found=0
TEST powergap-objects frame=400 template=SpellBookFullyArmedCaster count=1 remaining=0
CMDTRIGGER book frame=400 set=ElvesSpellBookCommandSet ok=1
CMDTRIGGER power frame=404 power=SpellBookEnshroudingMistLorien module=1 ready=1 readyIn=-154 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=408 player=Player_1 button=Command_SpellBookEnshroudingMistLorien slot=10 valid=1
MAPWIDE object frame=410 template=EnshroudingMistLorienPing alive=1 pos=1900,1900 lifeLeft=1799
CMDTRIGGER power frame=411 power=SpellBookEnshroudingMistLorien module=1 ready=0 readyIn=21598 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=415 player=Player_1 button=Command_SpellBookEnshroudingMistLorien slot=10 valid=0
SPELLPAYLOADS buff frame=480 object=PlyrCreeps:SpellEdrFoot:1 health=998.0 list=LorienMist remaining=440 dealt=0.670 taken=1.490 speed=0.400
SPELLPAYLOADS buff frame=480 object=PlyrCreeps:SpellEdrFoot:2 health=1000.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=480 object=PlyrCreeps:SpellEdrChampion:0 health=940.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=480 object=PlyrCreeps:SpellEdrEngine:0 health=940.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=480 object=Player_1:SpellEdrFoot:3 health=1000.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
TEST powergap-objects frame=500 template=SpellBookFullyArmedCaster count=0 remaining=0
SPELLPAYLOADS buff frame=590 object=PlyrCreeps:SpellEdrFoot:1 health=994.0 list=LorienMist remaining=390 dealt=0.670 taken=1.490 speed=0.400
SPELLPAYLOADS buff frame=590 object=PlyrCreeps:SpellEdrFoot:2 health=1000.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=590 object=PlyrCreeps:SpellEdrChampion:0 health=820.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=590 object=PlyrCreeps:SpellEdrEngine:0 health=820.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=590 object=Player_1:SpellEdrFoot:3 health=1000.0 list=LorienMist remaining=-1 dealt=1.000 taken=1.000 speed=1.000
MAPWIDE object frame=602 template=EnshroudingMistLorienPing alive=0
CMDTRIGGER book frame=620 set=DwarvesSpellBookCommandSet ok=1
CMDTRIGGER power frame=624 power=SpellBookDurinsDay module=1 ready=1 readyIn=-374 requirements=1 allowed=1 accepted=0
TEST weather frame=628 state=0 end=0
CMDTRIGGER cast frame=630 player=Player_1 button=Command_SpellBookDurinsDay slot=8 valid=1
TEST weather frame=632 state=1 end=1531
TEST powergap-objects frame=632 template=CloudBreak_Healing count=1 remaining=449
MAPWIDE count frame=632 template=DurinsDaySunbeam count=90 minLife=149 maxLife=209 extent=0,0,3600,3250
CMDTRIGGER power frame=633 power=SpellBookDurinsDay module=1 ready=0 readyIn=13498 requirements=1 allowed=1 accepted=1
CMDTRIGGER power frame=633 power=SpellBookCloudBreak_Healing module=1 ready=0 readyIn=106 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=635 player=Player_1 button=Command_SpellBookDurinsDay slot=8 valid=0
SPELLPAYLOADS buff frame=700 object=Player_1:SpellEdrFoot:0 health=533.0 list=- remaining=-1 dealt=1.500 taken=0.670 speed=1.000
SPELLPAYLOADS buff frame=700 object=Player_1:SpellEdrChampion:0 health=533.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=700 object=Player_1:SpellEdrBeast:0 health=533.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=700 object=Player_1:SpellEdrEngine:0 health=500.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=700 object=PlyrCreeps:SpellEdrFoot:0 health=500.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:SpellEdrFoot:0 health=725.0 list=- remaining=-1 dealt=1.500 taken=0.670 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:SpellEdrChampion:0 health=725.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:SpellEdrBeast:0 health=725.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:SpellEdrEngine:0 health=500.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:SpellEdrFoot:0 health=500.0 list=- remaining=-1 dealt=1.000 taken=1.000 speed=1.000
TEST powergap-objects frame=1100 template=CloudBreak_Healing count=0 remaining=0
MAPWIDE count frame=1170 template=SpellEdrFoot count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=1170 template=SpellEdrRider count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=1170 template=SpellEdrChampion count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=1170 template=SpellEdrBeast count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=1170 template=SpellEdrEngine count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
MAPWIDE count frame=1170 template=SpellEdrBand count=0 minLife=-1 maxLife=-1 extent=0,0,3600,3250
LINES
}

camouflage() {
    covers 480 || return 0
    while read -r template x y stealthed; do
        grep -Eq "^TEST stealth-look 480 $template id=[0-9]+ owner=3 x=$x y=$y stealthed=$stealthed " "$log" || {
            printf 'Missing in %s: camouflage %s %s %s stealthed=%s\n' "$phase" "$template" "$x" "$y" "$stealthed" >&2
            return 1
        }
    done <<'ACTORS'
SpellEdrChampion 1760.0 1900.0 1
SpellEdrChampion 1680.0 1900.0 0
SpellEdrFoot 1780.0 1860.0 0
SpellEdrBand 1780.0 1940.0 1
ACTORS
}

check() {
    grep -Fq 'Command_SpellBookWestfoldHorn' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done || return 1
    camouflage
}
