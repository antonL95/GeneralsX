check() {
    if covers 255; then
        for troll in TreeApproachFindTroll TreeApproachGrabTroll; do
            grep -q "^TEST tree-grab-approach frame=255 object=$troll held_tree=0 weaponset=0 weaponstate=0 trunk_shown=-*[0-9] standing=1 toppled=0 " "$log" || { echo "FAIL tree not standing before the order for $troll"; return 1; }
        done
    fi
    if covers 258; then
        grep -q '^TEST tree-grab-approach-find frame=258 sent=1' "$log" || { echo "FAIL find a tree button refused"; return 1; }
    fi
    if covers 260; then
        grep -q '^TEST tree-grab-approach-order frame=260 sent=1' "$log" || { echo "FAIL grab tree order not sent"; return 1; }
    fi
    for frame in 450 700; do
        if covers "$frame"; then
            for troll in TreeApproachFindTroll TreeApproachGrabTroll; do
                grep -q "^TEST tree-grab-approach frame=$frame object=$troll held_tree=1 weaponset=1 weaponstate=1 trunk_shown=1 .*beside_toppled=0" "$log" || { echo "FAIL $troll does not hold its tree: $(grep "^TEST tree-grab-approach frame=$frame object=$troll " "$log")"; return 1; }
            done
        fi
    done
}
