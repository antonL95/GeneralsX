check() {
    if covers 238; then
        grep -E '^TEST hobbit-stealth 238 CamouflageReachFarHider .*stealth=1 detected=0 ' "$log" || return 1
        grep -E '^TEST hobbit-stealth 238 CamouflageReachNearHider .*stealth=1 detected=0 ' "$log" || return 1
    fi
    for frame in 243 250; do
        if covers "$frame"; then
            grep -E "^TEST hobbit-stealth $frame CamouflageReachFarHider .*stealth=1 detected=1 " "$log" || return 1
            grep -E "^TEST hobbit-stealth $frame CamouflageReachNearHider .*stealth=1 detected=0 " "$log" || return 1
        fi
    done
}
