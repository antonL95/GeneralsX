check() {
    covers 250 || return 0
    grep -q "^TEST ini-source-weapon frame=250 weapon=EasterlingSword range=[0-9.]* preattack=18 firing=30 fps=30$" "$log" || { echo "FAIL EasterlingSword timing is not the archive GameData (want preattack=18 firing=30)"; grep "^TEST ini-source-weapon frame=250 weapon=EasterlingSword" "$log"; return 1; }
    grep -q "^TEST ini-source-weapon frame=250 weapon=DorwinionPilumThrown range=330 " "$log" || { echo "FAIL DorwinionPilumThrown range is not the archive GameData (want 330)"; grep "^TEST ini-source-weapon frame=250 weapon=DorwinionPilumThrown" "$log"; return 1; }
}
