lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=ElvesSpellBookCommandSet ok=1
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookArrowVolleyLorien slot=2 valid=1
TEST powergap-objects frame=262 template=SpellBookArrowVolley count=1 remaining=299
TEST powergap-objects frame=262 template=SpellBookArrowVolleyLorienDamagerEgg count=1 remaining=0
CMDTRIGGER power frame=263 power=SpellBookArrowVolleyLorien module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookArrowVolleyLorien slot=2 valid=0
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=390 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=393 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=396 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=399 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
TEST powergap-objects frame=400 template=SpellBookArrowVolleyLorienDamager count=0 remaining=0
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=402 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeFoot:5 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeFoot:6 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeFoot:1 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeChampion:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeBeast:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=405 object=PlyrCreeps:SpellStrikeHall:0 health=10000.0 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=898 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=408 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=895 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=411 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=892 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=414 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=889 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=417 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=886 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=420 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=876 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=430 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=746 dealt=1.000 taken=1.330
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=560 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellStrikeKeep:0 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=Player_1:SpellStrikeHall:0 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellStrikeHall:2 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellStrikeHall:3 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellStrikeFoot:3 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=599 object=PlyrCreeps:SpellStrikeFoot:4 health=1000.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
CMDTRIGGER cast frame=600 player=Player_1 button=Command_SpellBookCastDown slot=11 valid=1
COMBATPARTIALS state frame=600 object=PlyrCreeps:SpellStrikeHall:1 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
TEST powergap-objects frame=602 template=SpellBookCastDownObject count=1 remaining=299
TEST powergap-objects frame=602 template=SpellBookCastDownPiece count=6 remaining=299
CMDTRIGGER power frame=603 power=SpellBookCastDown module=1 ready=0 readyIn=21598 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=610 player=Player_1 button=Command_SpellBookCastDown slot=11 valid=0
COMBATPARTIALS state frame=630 object=PlyrCreeps:SpellStrikeHall:1 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=631 object=PlyrCreeps:SpellStrikeHall:1 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=632 object=PlyrCreeps:SpellStrikeHall:1 health=8500.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=642 object=PlyrCreeps:SpellStrikeHall:1 health=8500.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=643 object=PlyrCreeps:SpellStrikeHall:1 health=8500.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=644 object=PlyrCreeps:SpellStrikeHall:1 health=7000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=660 object=PlyrCreeps:SpellStrikeHall:1 health=7000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=661 object=PlyrCreeps:SpellStrikeHall:1 health=7000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=662 object=PlyrCreeps:SpellStrikeHall:1 health=5750.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=708 object=PlyrCreeps:SpellStrikeHall:1 health=5750.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=709 object=PlyrCreeps:SpellStrikeHall:1 health=5750.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=710 object=PlyrCreeps:SpellStrikeHall:1 health=5000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=PlyrCreeps:SpellStrikeKeep:0 health=7500.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=Player_1:SpellStrikeHall:0 health=5000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=PlyrCreeps:SpellStrikeHall:2 health=9250.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=PlyrCreeps:SpellStrikeHall:3 health=10000.0 max=10000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=PlyrCreeps:SpellStrikeFoot:3 health=800.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=730 object=PlyrCreeps:SpellStrikeFoot:4 health=925.0 max=1000.0 list=- remaining=-1 dealt=1.000 taken=1.000
TEST powergap-objects frame=960 template=SpellBookCastDownObject count=0 remaining=0
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeFoot:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeFoot:5 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeFoot:6 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeFoot:1 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeFoot:2 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=Player_1:SpellStrikeFoot:0 health=1000.0 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeChampion:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeBeast:0 health=912.5 max=1000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=1310 object=PlyrCreeps:SpellStrikeHall:0 health=9912.5 max=10000.0 list=LorienVolleyDebuff remaining=-1 dealt=1.000 taken=1.000
LINES
}

check() {
    grep -Fq 'Command_SpellBookCastDown' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
