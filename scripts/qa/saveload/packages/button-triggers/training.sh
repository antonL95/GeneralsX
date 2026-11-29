line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Eq "^BUTTONTRIGGER $1" "$log" || {
        printf 'button-triggers: missing %s\n' "$1" >&2
        grep '^BUTTONTRIGGER' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' buttontrigger-buy ' "$out/commands.txt" || return 0
    for expected in \
        'book frame=29 power=SpellBookElvenGifts module=1 unlocked=0 accepted=0 granted=0 points=20$' \
        'buy frame=30 button=Command_PurchaseSpellElvenGifts slot=0 purchases=1 casts=1$' \
        'book frame=33 power=SpellBookElvenGifts module=1 unlocked=1 accepted=1 granted=1 points=15$' \
        'book frame=39 power=SpellBookPassiveDwarvenRiches module=1 unlocked=0 accepted=0 granted=0 points=15$' \
        'buy frame=40 button=Command_PurchaseSpellDwarvenRiches slot=1 purchases=1 casts=1$' \
        'book frame=43 power=SpellBookPassiveDwarvenRiches module=1 unlocked=1 accepted=1 granted=1 points=0$' \
        'buy frame=50 button=Command_PurchaseSpellBountifulHarvest slot=2 purchases=1 casts=1$' \
        'book frame=53 power=SpellBookBountifulHarvest module=1 unlocked=0 accepted=0 granted=1 points=0$' \
        'buy frame=60 button=Command_PurchaseSpellElvenGifts slot=0 purchases=1 casts=1$' \
        'book frame=63 power=SpellBookElvenGifts module=1 unlocked=1 accepted=1 granted=1 points=0$' \
        'power frame=79 power=SpecialAbilityDwarvenFortressEraChoiceSound module=1 ready=1 accepted=0$' \
        'upgrade frame=80 button=Command_PurchaseUpgradeDwarvenFortressHobbitEra slot=2 triggers=1$' \
        'power frame=83 power=SpecialAbilityDwarvenFortressEraChoiceSound module=1 ready=1 accepted=0$' \
        'player-upgrade frame=83 upgrade=Upgrade_HobbitErebor complete=1$' \
        'book frame=300 power=SpellBookElvenGifts module=1 unlocked=1 accepted=[01] granted=1 points=0$' \
        'book frame=300 power=SpellBookPassiveDwarvenRiches module=1 unlocked=1 accepted=[01] granted=1 points=0$' \
        'book frame=300 power=SpellBookBountifulHarvest module=1 unlocked=0 accepted=0 granted=1 points=0$' \
        'power frame=300 power=SpecialAbilityDwarvenFortressEraChoiceSound module=1 ready=1 accepted=0$'
    do
        line "$expected" || return 1
    done
}
