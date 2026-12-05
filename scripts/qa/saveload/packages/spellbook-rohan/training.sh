lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=RohanSpellBookCommandSet ok=1
CMDTRIGGER power frame=255 power=SpellBookDraft module=1 ready=1 readyIn=-5 requirements=1 allowed=1 accepted=0
COMBATPARTIALS state frame=255 object=Player_1:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookDraft slot=1 valid=1
TEST powergap-objects frame=262 template=DraftArmorBonus count=1 remaining=59
CMDTRIGGER power frame=263 power=SpellBookDraft module=1 ready=0 readyIn=2998 requirements=1 allowed=1 accepted=1
CMDTRIGGER power frame=263 power=SpellBookDraft_ArmourBonus module=1 ready=0 readyIn=106 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=268 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft remaining=0 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=268 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft_Armour remaining=899 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=899 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanEngine:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellRohanEngine:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
TEST check-upgrade frame=268 found=1
TEST check-upgrade frame=269 found=0
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookDraft slot=1 valid=0
TEST powergap-objects frame=330 template=DraftArmorBonus count=0 remaining=0
TEST weather frame=398 state=0 end=0
CMDTRIGGER power frame=398 power=SpellBookRohanCloudBreak module=1 ready=1 readyIn=-148 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=400 player=Player_1 button=Command_SpellBookRohanCloudBreak slot=8 valid=1
COMBATPARTIALS state frame=400 object=Player_1:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=401 object=Player_1:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
TEST weather frame=402 state=4 end=1301
TEST powergap-objects frame=402 template=CloudBreak_Healing count=1 remaining=449
MAPWIDE count frame=402 template=CloudBreakSunbeam count=90 minLife=149 maxLife=209 extent=0,0,3600,3250
COMBATPARTIALS state frame=402 object=Player_1:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
CMDTRIGGER power frame=403 power=SpellBookRohanCloudBreak module=1 ready=0 readyIn=13498 requirements=1 allowed=1 accepted=1
CMDTRIGGER power frame=403 power=SpellBookCloudBreak_Healing module=1 ready=0 readyIn=106 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=403 object=Player_1:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=404 object=Player_1:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=409 object=Player_1:SpellRohanFoot:0 health=53.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=410 object=Player_1:SpellRohanFoot:0 health=53.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
CMDTRIGGER cast frame=410 player=Player_1 button=Command_SpellBookRohanCloudBreak slot=8 valid=0
COMBATPARTIALS state frame=430 object=Player_1:SpellRohanFoot:0 health=62.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=430 object=Player_1:SpellRohanChampion:0 health=62.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=Player_1:SpellRohanBeast:0 health=62.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=Player_1:SpellRohanEngine:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellRohanFoot:0 health=50.0 max=100.0 list=- remaining=-1 dealt=1.000 taken=1.000
TEST powergap-objects frame=845 template=CloudBreak_Healing count=1 remaining=6
TEST powergap-objects frame=855 template=CloudBreak_Healing count=0 remaining=0
COMBATPARTIALS state frame=1150 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft remaining=0 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=1150 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft_Armour remaining=17 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=17 dealt=1.000 taken=0.860
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanEngine:0 health=50.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=Player_1:SpellRohanEngine:0 health=50.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:SpellRohanFoot:0 health=50.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1150 object=PlyrCreeps:SpellRohanFoot:0 health=50.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft remaining=0 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:RohanPeasant1:0 health=145.0 max=145.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanFoot:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanChampion:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanBeast:0 health=100.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanEngine:0 health=50.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=Player_1:SpellRohanEngine:0 health=50.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=PlyrCreeps:RohanPeasant1:0 health=115.0 max=115.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=PlyrCreeps:SpellRohanFoot:0 health=50.0 max=100.0 list=SpellBookDraft remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1175 object=PlyrCreeps:SpellRohanFoot:0 health=50.0 max=100.0 list=SpellBookDraft_Armour remaining=-1 dealt=1.000 taken=1.000
TEST weather frame=1295 state=4 end=1301
TEST weather frame=1305 state=0 end=0
LINES
}

check() {
    grep -Fq 'Command_SpellBookDraft' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
