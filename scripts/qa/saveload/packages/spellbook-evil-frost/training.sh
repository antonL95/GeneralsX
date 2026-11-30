lines() {
    cat <<'LINES'
CMDTRIGGER book frame=250 set=IsengardSpellBookCommandSet ok=1
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvHall0:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvHall1:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvHall2:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvNear:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvOut:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvAura:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=Player_1:FrostAvOwn:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=259 object=PlyrCreeps:FrostAvHero:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER cast frame=260 player=Player_1 button=Command_SpellBookAvalanche slot=11 valid=1
TEST powergap-objects frame=262 template=SpellBookAvalanche count=0 remaining=0
TEST powergap-objects frame=262 template=SpellBookAvalancheSecond count=0 remaining=0
TEST powergap-objects frame=262 template=Avalanchechunk count=0 remaining=0
CMDTRIGGER power frame=263 power=SpellBookAvalanche module=1 ready=0 readyIn=21598 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=270 player=Player_1 button=Command_SpellBookAvalanche slot=11 valid=0
TEST powergap-objects frame=300 template=SpellBookAvalanche count=1 remaining=886
TEST powergap-objects frame=300 template=SpellBookAvalancheSecond count=0 remaining=0
TEST powergap-objects frame=300 template=Avalanchechunk count=8 remaining=0
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvHall0:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvHall1:0 health=99960.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvHall2:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvNear:0 health=97600.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvOut:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvAura:0 health=100000.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
SPELLPAYLOADS buff frame=300 object=Player_1:FrostAvOwn:0 health=98400.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:FrostAvHero:0 health=98320.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
TEST powergap-objects frame=330 template=SpellBookAvalanche count=1 remaining=856
TEST powergap-objects frame=330 template=SpellBookAvalancheSecond count=1 remaining=196
TEST powergap-objects frame=330 template=Avalanchechunk count=8 remaining=0
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvHall0:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvHall1:0 health=99760.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvHall2:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvNear:0 health=96000.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvOut:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvAura:0 health=100000.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
SPELLPAYLOADS buff frame=360 object=Player_1:FrostAvOwn:0 health=95200.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=360 object=PlyrCreeps:FrostAvHero:0 health=97200.0 list=FrozenLandSpeedModifier remaining=77 dealt=1.000 taken=1.000 speed=0.670
CMDTRIGGER book frame=380 set=WildSpellBookCommandSet ok=1
CMDTRIGGER power frame=395 power=SpellBookFrozenLand module=1 ready=1 readyIn=-145 requirements=1 allowed=1 accepted=0
TEST powergap-objects frame=400 template=SpellBookAvalanche count=1 remaining=786
TEST powergap-objects frame=400 template=SpellBookAvalancheSecond count=1 remaining=126
TEST powergap-objects frame=400 template=Avalanchechunk count=0 remaining=0
CMDTRIGGER cast frame=400 player=Player_1 button=Command_SpellBookFrozenLand slot=1 valid=1
TEST powergap-objects frame=402 template=FrozenLandPing count=1 remaining=0
CMDTRIGGER power frame=403 power=SpellBookFrozenLand module=1 ready=0 readyIn=5398 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=410 player=Player_1 button=Command_SpellBookFrozenLand slot=1 valid=0
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnNear:0 health=100000.0 list=FrozenLandLeadership remaining=82 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnFar:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnHero:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=410 object=PlyrCreeps:FrostFlEnemyNear:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=0.900
SPELLPAYLOADS buff frame=410 object=PlyrCreeps:FrostFlEnemyFar:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnNear:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnFar:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=410 object=Player_1:FrostFlOwnHero:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=410 object=PlyrCreeps:FrostFlEnemyNear:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=82 dealt=1.000 taken=1.000 speed=0.900
SPELLPAYLOADS buff frame=410 object=PlyrCreeps:FrostFlEnemyFar:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnNear:0 health=100000.0 list=FrozenLandLeadership remaining=82 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnFar:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnHero:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=PlyrCreeps:FrostFlEnemyNear:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=0.900
SPELLPAYLOADS buff frame=470 object=PlyrCreeps:FrostFlEnemyFar:0 health=100000.0 list=FrozenLandLeadership remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnNear:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnFar:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=Player_1:FrostFlOwnHero:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=470 object=PlyrCreeps:FrostFlEnemyNear:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=82 dealt=1.000 taken=1.000 speed=0.900
SPELLPAYLOADS buff frame=470 object=PlyrCreeps:FrostFlEnemyFar:0 health=100000.0 list=MMFrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER book frame=980 set=AngmarSpellBookCommandSet ok=1
CMDTRIGGER power frame=995 power=SpellBookUnrelentingSun_SpeedBonus module=1 ready=1 readyIn=-745 requirements=1 allowed=1 accepted=0
TEST weather frame=998 state=0 end=0
SPELLPAYLOADS buff frame=999 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunEnemy:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunHero:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunBeast:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunEngine:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunEnemy:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunHero:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunBeast:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunEngine:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=999 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER cast frame=1000 player=Player_1 button=Command_SpellBookHaradUnrelentingSun slot=8 valid=1
TEST weather frame=1002 state=4 end=1901
TEST powergap-objects frame=1002 template=UnrelentingSun_SpeedBonus count=1 remaining=449
MAPWIDE count frame=1002 template=UnrelentingSunSunbeam count=16 minLife=449 maxLife=449 extent=0,0,3600,3250
CMDTRIGGER power frame=1003 power=SpellBookUnrelentingSun_SpeedBonus module=1 ready=0 readyIn=10798 requirements=1 allowed=1 accepted=1
CMDTRIGGER cast frame=1010 player=Player_1 button=Command_SpellBookHaradUnrelentingSun slot=8 valid=0
SPELLPAYLOADS buff frame=1010 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=82 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunEnemy:0 health=99998.9 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunHero:0 health=99967.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunBeast:0 health=99956.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunEngine:0 health=99967.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1010 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunEnemy:0 health=99998.9 list=UnrelentingSun_SpeedDebuffBonus remaining=82 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunHero:0 health=99967.0 list=UnrelentingSun_SpeedDebuffBonus remaining=82 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunBeast:0 health=99956.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunEngine:0 health=99967.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1010 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=52 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunEnemy:0 health=99997.8 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunHero:0 health=99934.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunBeast:0 health=99912.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunEngine:0 health=99934.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunEnemy:0 health=99997.8 list=UnrelentingSun_SpeedDebuffBonus remaining=52 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunHero:0 health=99934.0 list=UnrelentingSun_SpeedDebuffBonus remaining=52 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunBeast:0 health=99912.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunEngine:0 health=99934.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1100 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvHall0:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvHall1:0 health=99760.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvHall2:0 health=100000.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvNear:0 health=95997.8 list=FrozenLandSpeedModifier remaining=67 dealt=1.000 taken=1.000 speed=0.442
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvOut:0 health=99997.8 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvAura:0 health=99997.8 list=FrozenLandSpeedModifier remaining=67 dealt=1.000 taken=1.000 speed=0.442
SPELLPAYLOADS buff frame=1150 object=Player_1:FrostAvOwn:0 health=95200.0 list=FrozenLandSpeedModifier remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1150 object=PlyrCreeps:FrostAvHero:0 health=97134.0 list=FrozenLandSpeedModifier remaining=67 dealt=1.000 taken=1.000 speed=0.442
SPELLPAYLOADS buff frame=1200 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=72 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunEnemy:0 health=99996.7 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunHero:0 health=99901.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunBeast:0 health=99868.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunEngine:0 health=99901.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1200 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunEnemy:0 health=99996.7 list=UnrelentingSun_SpeedDebuffBonus remaining=72 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunHero:0 health=99901.0 list=UnrelentingSun_SpeedDebuffBonus remaining=72 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunBeast:0 health=99868.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunEngine:0 health=99901.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1200 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=32 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunEnemy:0 health=99995.6 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunHero:0 health=99868.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunBeast:0 health=99824.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunEngine:0 health=99868.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunEnemy:0 health=99995.6 list=UnrelentingSun_SpeedDebuffBonus remaining=32 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunHero:0 health=99868.0 list=UnrelentingSun_SpeedDebuffBonus remaining=32 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunBeast:0 health=99824.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunEngine:0 health=99868.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1300 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=32 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunEnemy:0 health=99994.5 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunHero:0 health=99835.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunBeast:0 health=99780.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunEngine:0 health=99835.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=Player_1:FrostSunOwn:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.200
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunEnemy:0 health=99994.5 list=UnrelentingSun_SpeedDebuffBonus remaining=32 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunHero:0 health=99835.0 list=UnrelentingSun_SpeedDebuffBonus remaining=32 dealt=1.000 taken=1.000 speed=0.660
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunBeast:0 health=99780.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunEngine:0 health=99835.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1420 object=PlyrCreeps:FrostSunHall:0 health=100000.0 list=UnrelentingSun_SpeedDebuffBonus remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER book frame=600 set=AngmarSpellBookCommandSet ok=1
CMDTRIGGER cast frame=610 player=Player_1 button=Command_SpellBookHaradWarChant slot=0 valid=1
CMDTRIGGER cast frame=615 player=Player_1 button=Command_SpellBookHaradSouthronBarricade slot=2 valid=0
COMBATPARTIALS ready frame=617 button=Command_SpellBookHaradSouthronBarricade ready=1 readyFrame=600
CMDTRIGGER cast frame=620 player=Player_1 button=Command_SpellBookHaradSouthronBarricade slot=2 valid=1
CMDTRIGGER cast frame=625 player=Player_1 button=Command_SpellBookHaradForthMenofDarkness slot=5 valid=0
COMBATPARTIALS ready frame=627 button=Command_SpellBookHaradForthMenofDarkness ready=1 readyFrame=600
CMDTRIGGER cast frame=630 player=Player_1 button=Command_SpellBookHaradForthMenofDarkness slot=5 valid=1
CMDTRIGGER cast frame=635 player=Player_1 button=Command_SpellBookTribesofHarad slot=6 valid=0
COMBATPARTIALS ready frame=637 button=Command_SpellBookTribesofHarad ready=1 readyFrame=600
CMDTRIGGER cast frame=640 player=Player_1 button=Command_SpellBookTribesofHarad slot=6 valid=1
SPELLPAYLOADS buff frame=640 object=Player_1:FrostHarOwn:0 health=100000.0 list=SpellBookWarChant remaining=1771 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=640 object=Player_1:FrostHarFar:0 health=100000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=640 object=Player_1:FrostHarBeast:0 health=100000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=640 object=PlyrCreeps:FrostHarEnemy:0 health=100000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
CMDTRIGGER cast frame=645 player=Player_1 button=Command_SpellBookHaradKhandishCharioteers slot=7 valid=0
COMBATPARTIALS ready frame=647 button=Command_SpellBookHaradKhandishCharioteers ready=1 readyFrame=600
CMDTRIGGER cast frame=650 player=Player_1 button=Command_SpellBookHaradKhandishCharioteers slot=7 valid=1
COMBATPARTIALS ready frame=660 button=Command_SpellBookHaradWarChant ready=0 readyFrame=6011
COMBATPARTIALS ready frame=660 button=Command_SpellBookHaradSouthronBarricade ready=0 readyFrame=6021
COMBATPARTIALS ready frame=660 button=Command_SpellBookHaradForthMenofDarkness ready=0 readyFrame=11431
COMBATPARTIALS ready frame=660 button=Command_SpellBookTribesofHarad ready=0 readyFrame=11441
COMBATPARTIALS ready frame=660 button=Command_SpellBookHaradKhandishCharioteers ready=0 readyFrame=16851
SPELLPAYLOADS summon frame=700 object=Player_1:HaradSentryTower:0 pos=2200,680 health=1050.0 max=1050.0 justBuilt=1 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=700 object=Player_1:HaradTribalCamp:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=1 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=700 object=Player_1:HaradKhanofRhun_Summoned:0 pos=1700,2300 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=1792
SPELLPAYLOADS summon frame=700 object=Player_1:HaradEasterlingHorde_Summoned:0 pos=1740,2300 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1792
SPELLPAYLOADS summon frame=700 object=Player_1:HaradEasterlingHorde_Summoned:1 pos=1680,2335 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1792
SPELLPAYLOADS summon frame=760 object=Player_1:HaradSentryTower:0 pos=2200,680 health=1050.0 max=1050.0 justBuilt=1 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=780 object=Player_1:HaradSentryTower:0 pos=2200,680 health=1050.0 max=1050.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=800 object=Player_1:HaradSentryTower:0 pos=2200,680 health=1050.0 max=1050.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=800 object=Player_1:HaradTribalCamp:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=800 object=Player_1:HaradKhanofRhun_Summoned:0 pos=1700,2300 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=1692
SPELLPAYLOADS summon frame=800 object=Player_1:HaradEasterlingHorde_Summoned:0 pos=1740,2300 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1692
SPELLPAYLOADS summon frame=800 object=Player_1:HaradEasterlingHorde_Summoned:1 pos=1680,2335 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1692
SPELLPAYLOADS summon frame=800 object=Player_1:HaradEasterlingHorde_Summoned:2 missing=1
SPELLPAYLOADS summon frame=800 object=Player_1:HaradKhandishChariot_Summoned:2 pos=2380,1825 health=3150.0 max=3150.0 justBuilt=0 contained=0 lifeLeft=2612
SPELLPAYLOADS summon frame=800 object=Player_1:HaradKhandishChariot_Summoned:3 missing=1
SPELLPAYLOADS summon frame=800 object=Player_1:HaradKhandishChariot_Summoned:0 pos=2440,1860 health=3150.0 max=3150.0 justBuilt=0 contained=0 lifeLeft=2612
SPELLPAYLOADS summon frame=900 object=Player_1:HaradSentryTower:0 pos=2200,680 health=1050.0 max=1050.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=900 object=Player_1:HaradTribalCamp:0 pos=1500,1270 health=2000.0 max=2000.0 justBuilt=0 contained=0 lifeLeft=-1
SPELLPAYLOADS summon frame=900 object=Player_1:HaradKhanofRhun_Summoned:0 pos=1700,2300 health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=1592
SPELLPAYLOADS summon frame=900 object=Player_1:HaradEasterlingHorde_Summoned:0 pos=1740,2300 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1592
SPELLPAYLOADS summon frame=900 object=Player_1:HaradEasterlingHorde_Summoned:1 pos=1680,2335 health=1.0 max=1.0 justBuilt=0 contained=15 lifeLeft=1592
SPELLPAYLOADS summon frame=900 object=Player_1:HaradKhandishChariot_Summoned:2 pos=2380,1825 health=3150.0 max=3150.0 justBuilt=0 contained=0 lifeLeft=2512
SPELLPAYLOADS summon frame=900 object=Player_1:HaradKhandishChariot_Summoned:0 pos=2440,1860 health=3150.0 max=3150.0 justBuilt=0 contained=0 lifeLeft=2512
LINES
}

check() {
    grep -Fq 'Command_SpellBookHaradUnrelentingSun' "$out/commands.txt" || return 0
    lines | while IFS= read -r line; do
        frame=$(printf '%s\n' "$line" | sed -E 's/^[^0-9]*frame[= ]([0-9]+).*/\1/')
        covers "$frame" || continue
        expect "$line" > /dev/null || return 1
    done
}
