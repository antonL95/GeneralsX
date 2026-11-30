check() {
    grep -Fq 'Command_SpellBookWarChant' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            grep -Eq "^$line\$" "$log" || {
                printf 'spellbook-isengard-early %s: no line matches %s\n' "$phase" "$line" >&2
                return 1
            }
        fi
    done <<'EOF'
COMBATPARTIALS ready frame=255 button=Command_SpellBookCrebain ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookWarChant ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookPalantirVision ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookMordorAllies ready=1 readyFrame=250
COMBATPARTIALS ready frame=255 button=Command_SpellBookIndustry ready=1 readyFrame=250
COMBATPARTIALS cast frame=260 button=Command_SpellBookWarChant valid=1
COMBATPARTIALS cast frame=262 button=Command_SpellBookPalantirVision valid=1
COMBATPARTIALS cast frame=264 button=Command_SpellBookCrebain valid=1
COMBATPARTIALS cast frame=266 button=Command_SpellBookMordorAllies valid=0
COMBATPARTIALS ready frame=267 button=Command_SpellBookMordorAllies ready=1 readyFrame=250
COMBATPARTIALS cast frame=268 button=Command_SpellBookMordorAllies valid=1
COMBATPARTIALS cast frame=270 button=Command_SpellBookIndustry valid=0
COMBATPARTIALS ready frame=271 button=Command_SpellBookIndustry ready=1 readyFrame=250
COMBATPARTIALS cast frame=272 button=Command_SpellBookIndustry valid=1
COMBATPARTIALS ready frame=280 button=Command_SpellBookCrebain ready=0 readyFrame=5665
COMBATPARTIALS ready frame=280 button=Command_SpellBookWarChant ready=0 readyFrame=5661
COMBATPARTIALS ready frame=280 button=Command_SpellBookPalantirVision ready=0 readyFrame=5663
COMBATPARTIALS ready frame=280 button=Command_SpellBookMordorAllies ready=0 readyFrame=11069
COMBATPARTIALS ready frame=280 button=Command_SpellBookIndustry ready=0 readyFrame=11073
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteFoot:0 health=20000.0 list=SpellBookWarChant remaining=1761 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteRider:0 health=20000.0 list=SpellBookWarChant remaining=1761 dealt=1.250 taken=0.800 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteFoot:1 health=20000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteBeast:0 health=20000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteChampion:0 health=20000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellWhiteFoot:0 health=20000.0 list=SpellBookWarChant remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteFoot:2 health=20000.0 list=PalantirVision remaining=1013 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteFoot:3 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=Player_1:SpellWhiteBeast:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=300 object=PlyrCreeps:SpellWhiteFoot:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
COMBATPARTIALS state frame=300 object=Player_1:IsengardArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustry remaining=8973 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:IsengardFurnace:0 health=2000.0 max=2000.0 list=SpellBookIndustry remaining=8973 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:IsengardArmory:1 health=1500.0 max=1500.0 list=SpellBookIndustry remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=PlyrCreeps:IsengardArmory:0 health=1500.0 max=1500.0 list=SpellBookIndustry remaining=-1 dealt=1.000 taken=1.000
COMBATPARTIALS state frame=300 object=Player_1:SpellWhiteHouse:0 health=20000.0 max=20000.0 list=SpellBookIndustry remaining=-1 dealt=1.000 taken=1.000
SPELLPAYLOADS summon frame=300 object=Player_1:Crebain:0 pos=2400,2300 health=2250.0 max=2250.0 justBuilt=1 contained=-1 lifeLeft=1765
SPELLPAYLOADS summon frame=300 object=Player_1:PalantirVisionPing:0 pos=2400,1900 health=999999.0 max=999999.0 justBuilt=0 contained=-1 lifeLeft=1763
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardMordorArcherHorde_Summon:0 missing=1
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardMordorPikemanHorde_Summoned:0 missing=1
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardGrishnakh_Summoned:0 missing=1
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardMordorFighterHorde_Summoned:0 missing=1
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardMordorFighterHorde_Summoned:1 missing=1
SPELLPAYLOADS summon frame=300 object=Player_1:IsengardMordorFighterHorde_Summoned:2 missing=1
SPELLPAYLOADS summon frame=320 object=Player_1:Crebain:0 pos=2400,2300 health=2250.0 max=2250.0 justBuilt=1 contained=-1 lifeLeft=1745
SPELLPAYLOADS summon frame=335 object=Player_1:Crebain:0 pos=2400,2300 health=2250.0 max=2250.0 justBuilt=0 contained=-1 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:Crebain:0 pos=2400,2300 health=2250.0 max=2250.0 justBuilt=0 contained=-1 lifeLeft=1665
SPELLPAYLOADS summon frame=400 object=Player_1:PalantirVisionPing:0 pos=2400,1900 health=999999.0 max=999999.0 justBuilt=0 contained=-1 lifeLeft=1663
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardMordorArcherHorde_Summon:0 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=20 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardMordorPikemanHorde_Summoned:0 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=20 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardGrishnakh_Summoned:0 pos=[0-9,]+ health=2000.0 max=2000.0 justBuilt=0 contained=-1 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardMordorFighterHorde_Summoned:0 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=20 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardMordorFighterHorde_Summoned:1 pos=[0-9,]+ health=1.0 max=1.0 justBuilt=0 contained=20 lifeLeft=1730
SPELLPAYLOADS summon frame=400 object=Player_1:IsengardMordorFighterHorde_Summoned:2 missing=1
SPELLPAYLOADS buff frame=600 object=Player_1:SpellWhiteFoot:2 health=20000.0 list=PalantirVision remaining=713 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=600 object=Player_1:SpellWhiteFoot:3 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellWhiteBeast:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellWhiteFoot:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellWhiteFoot:2 health=20000.0 list=MordorUngolDebuff remaining=56 dealt=0.850 taken=1.180 speed=1.000
SPELLPAYLOADS buff frame=600 object=PlyrCreeps:SpellWhiteFoot:3 health=20000.0 list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=600 object=Player_1:SpellWhiteFoot:5 health=20000.0 list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=Player_1:SpellWhiteFoot:2 health=20000.0 list=PalantirVision remaining=63 dealt=1.000 taken=1.000 speed=1.150
SPELLPAYLOADS buff frame=1250 object=Player_1:SpellWhiteFoot:3 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=Player_1:SpellWhiteBeast:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=PlyrCreeps:SpellWhiteFoot:1 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=PlyrCreeps:SpellWhiteFoot:2 health=20000.0 list=MordorUngolDebuff remaining=66 dealt=0.850 taken=1.180 speed=1.000
SPELLPAYLOADS buff frame=1250 object=PlyrCreeps:SpellWhiteFoot:3 health=20000.0 list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1250 object=Player_1:SpellWhiteFoot:5 health=20000.0 list=MordorUngolDebuff remaining=-1 dealt=1.000 taken=1.000 speed=1.000
SPELLPAYLOADS buff frame=1350 object=Player_1:SpellWhiteFoot:2 health=20000.0 list=PalantirVision remaining=-1 dealt=1.000 taken=1.000 speed=1.000
EOF
}
