prepare() {
    awk -v end="$end" '$1 <= end' "$package_dir/commands.txt"
    frame=154
    while [ "$frame" -le 520 ] && [ "$frame" -le "$end" ]; do
        printf '%s friendly-contact-probe Player_1 FriendlyContactWest 0 Player_1:FriendlyContactEast:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactEast 0 Player_1:FriendlyContactWest:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactHero 0 Player_1:FriendlyContactParked:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactParked 0 Player_1:FriendlyContactHero:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactKnights 0 Player_1:FriendlyContactPikes:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactPikes 0 Player_1:FriendlyContactKnights:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactRider 0 PlyrCreeps:FriendlyContactFoe:0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactStackA 0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactStackB 0\n' "$frame"
        printf '%s friendly-contact-probe Player_1 FriendlyContactCharger 0\n' "$frame"
        printf '%s friendly-contact-probe PlyrCreeps FriendlyContactVictim 0\n' "$frame"
        printf '%s friendly-contact-probe PlyrCreeps FriendlyContactFoe 0\n' "$frame"
        frame=$((frame + 2))
    done
    for name in West East Parked Hero Knights Pikes Rider Charger StackA StackB; do
        [ "$end" -lt 522 ] || printf '522 destroy Player_1 FriendlyContact%s 0\n' "$name"
    done
    [ "$end" -lt 522 ] || printf '522 destroy PlyrCreeps FriendlyContactFoe 0\n522 destroy PlyrCreeps FriendlyContactVictim 0\n'
}

check() {
    covers 520 || return 0
    awk -f "$package_dir/check.awk" "$out/continue.log" "$log"
}
