check() {
    lady='toggled=0 level2=[01] level3=0'
    dernhelm='set=RohanEowynCommandSet_Dernhelm toggled=1 level2=0 level3=1'
    returned='set=RohanEowynCommandSet toggled=0 level2=1 level3=0'
    for frame in 260 620 800; do
        if covers "$frame"; then
            grep -q "^TEST hero-ability-press frame=$frame .* accepted=1" "$log" || { echo "FAIL toggle button refused frame=$frame"; return 1; }
        fi
    done
    if covers 258; then
        grep -q "^TEST weapon-mode-persist frame=258 set=RohanEowynCommandSet $lady" "$log" || { echo "FAIL hero did not start on foot as the lady"; return 1; }
    fi
    for frame in 275 420 600 815 960; do
        if covers "$frame"; then
            grep -q "^TEST weapon-mode-persist frame=$frame $dernhelm" "$log" || { echo "FAIL toggled form did not last frame=$frame"; return 1; }
        fi
    done
    for frame in 635 780; do
        if covers "$frame"; then
            grep -q "^TEST weapon-mode-persist frame=$frame $returned" "$log" || { echo "FAIL hero did not return and stay frame=$frame"; return 1; }
        fi
    done
}
