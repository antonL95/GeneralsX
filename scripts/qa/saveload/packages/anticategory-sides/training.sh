side() {
    if ! grep -Eq "^HORN frame=$1 player=$2 ordinal=$3 list=$4 $5\$" "$log"; then
        printf 'Missing in %s: frame=%s player=%s ordinal=%s list=%s %s\n' "$phase" "$1" "$2" "$3" "$4" "$5" >&2
        grep -F "HORN frame=$1 player=$2 ordinal=$3 list=$4 " "$log" >&2 || :
        return 1
    fi
}

untouched='active=0 remaining=0 mask=0'
hit='active=1 remaining=[1-9][0-9]* mask=2'

check() {
    words=WormtongueVenomousWordsDebuff
    chill=BoromirGondorHornAntiCategory
    dominion=CampaignSauronDominionDebuff
    blessing=ArwenTinuvielBlessing
    if covers 1175; then
        expect 'TEST frame 1175: power SpecialAbilityWormtongueVenomousWords button Command_SpecialAbilityWormtongueVenomousWords' || return 1
    fi
    if covers 1210; then
        expect 'TEST frame 1210: power ElrondRingOfAir button Command_HourOfTheWitchKingDualButton' || return 1
    fi
    if covers 1200; then
        side 1200 Player_1 0 "$words" "$untouched" || return 1
        side 1200 PlyrCivilian 0 "$words" "$untouched" || return 1
        side 1200 PlyrCreeps 0 "$words" "$hit" || return 1
        side 1200 PlyrCreeps 1 "$words" "$untouched" || return 1
    fi
    if covers 1215; then
        expect 'TEST frame 1215: power SpecialAbilityCampaignSauronDominion button Command_SpecialAbilityCampaignSauronDominion' || return 1
    fi
    if covers 1220; then
        expect 'TEST frame 1220: power SpecialAbilityArwenTinuvielBlessing button Command_SpecialAbilityTinuvielBlessing' || return 1
    fi
    if covers 1245; then
        side 1245 Player_1 2 "$dominion" "$untouched" || return 1
        side 1245 PlyrCivilian 2 "$dominion" "$untouched" || return 1
        side 1245 PlyrCreeps 4 "$dominion" "$hit" || return 1
        side 1245 Player_1 3 "$blessing" "$hit" || return 1
        side 1245 PlyrCivilian 3 "$blessing" "$hit" || return 1
        side 1245 PlyrCreeps 5 "$blessing" "$untouched" || return 1
    fi
    if covers 1290; then
        side 1290 Player_1 1 "$chill" "$untouched" || return 1
        side 1290 PlyrCivilian 1 "$chill" "$untouched" || return 1
        side 1290 PlyrCreeps 2 "$chill" "$hit" || return 1
        side 1290 PlyrCreeps 3 "$chill" "$untouched" || return 1
    fi
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "HORN" && $2 ~ /^frame=/ { split($2, f, "="); if (f[2] >= first) print }' "$out/$phase.log" > "$out/anticategory-$phase.txt"
    done
    diff -u "$out/anticategory-continue.txt" "$out/anticategory-resume.txt"
}
