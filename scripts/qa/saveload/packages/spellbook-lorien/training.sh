lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=ElvesSpellBookCommandSet ok=1
CMDTRIGGER power frame=255 power=SpellBookRallyingCallElves module=1 ready=1 readyIn=-5 requirements=1 allowed=1 accepted=0
CMDTRIGGER power frame=255 power=SpellBookCloudBreakLorien module=1 ready=1 readyIn=-5 requirements=1 allowed=1 accepted=0
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookRallyingCallElves slot=0 valid=1
CMDTRIGGER power frame=263 power=SpellBookRallyingCallElves module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=268 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=1793 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=268 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=268 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=SpellBookRallyingCallModifier remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookRallyingCallElves slot=0 valid=0
TEST weather frame=398 state=0 end=0
CMDTRIGGER cast frame=400 player=Player_1 button=Command_SpellBookLorienCloudBreak slot=8 valid=1
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=401 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
TEST weather frame=402 state=1 end=1301
TEST powergap-objects frame=402 template=CloudBreak_AiyaErendil count=1 remaining=899
MAPWIDE count frame=402 template=CloudBreakSunbeamLorien count=90 minLife=149 maxLife=209 extent=0,0,3600,3250
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER power frame=403 power=SpellBookCloudBreakLorien module=1 ready=0 readyIn=13498 requirements=1 allowed=1 accepted=1
CMDTRIGGER power frame=403 power=SpellBookCloudBreak_AiyaErendil module=1 ready=0 readyIn=106 requirements=1 allowed=1 accepted=1
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=89 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=89 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=89 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=403 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=403 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=89 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=410 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=410 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=82 dealt=1.000 taken=1.180
CMDTRIGGER cast frame=410 player=Player_1 button=Command_SpellBookLorienCloudBreak slot=8 valid=0
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=470 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=470 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=82 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=82 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=530 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=530 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=82 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=42 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=42 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=42 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1290 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=1290 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=42 dealt=1.000 taken=1.180
TEST powergap-objects frame=1290 template=CloudBreak_AiyaErendil count=1 remaining=11
TEST weather frame=1295 state=1 end=1301
TEST powergap-objects frame=1305 template=CloudBreak_AiyaErendil count=0 remaining=0
TEST weather frame=1305 state=0 end=0
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=22 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=22 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=22 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=22 dealt=1.000 taken=1.180
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.250 taken=0.800
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienFoot:1 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienBeast:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=Player_1:SpellLorienEngine:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=PlyrCreeps:SpellLorienFoot:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendil remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1395 object=PlyrCreeps:SpellLorienChampion:0 health=100.0 max=100.0 list=CloudBreak_AiyaErendilDebuff remaining=-1 dealt=1.000 taken=1.000
LINES
}

check() {
    grep -Fq 'Command_SpellBookLorienCloudBreak' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
