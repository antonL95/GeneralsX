prepare() {
    if grep -q '^80 skirmish-tactic-guard ' "$out/commands.txt"; then
        printf '%s\n' 'set environment GENERALSX_RETAIL_SKIRMISH_AI brutal' 'set environment GENERALSX_SKIRMISH_AI_TRACE 1' >> "$out/start.gdb"
    fi
}

check() {
    if ! grep -q '^80 skirmish-tactic-guard ' "$out/continue.txt"; then
        return 0
    fi
    escorts=$(awk -F '\t' '$1 == "AI_FLAG_CAPTURE" && $2 < 80 && $3 == 4 { print $6; exit }' "$out/continue.log")
    case "$escorts" in
        [0-9]) ;;
        *)
            printf 'Missing AI flag squad before the save (%s)\n' "$phase"
            return 1
            ;;
    esac
    hero=$(sed -n 's/^TEST frame 45: create MordorGorbag for Player_2 id=\([0-9][0-9]*\) .*/\1/p' "$out/continue.log")
    squad=$(awk -F '\t' '$1 == "AI_FLAG_CAPTURE" && $2 < 80 && $3 == 4 { print $9; exit }' "$out/continue.log")
    case ",$squad," in
        *",$hero,"*)
            printf 'Hero %s without CAN_ATTACK recruited into the flag squad %s (%s)\n' "$hero" "$squad" "$phase"
            return 1
            ;;
    esac
    for frame in 80 81; do
        if covers "$frame"; then
            expect "TEST skirmish-guard frame=$frame index=0 guarding=0" || return 1
            expect "TEST skirmish-guard frame=$frame index=1 guarding=0" || return 1
        fi
    done
    if covers 620; then
        grep -Eq '^TEST neutralstate frame=620 object=CaptureFlag .* owner=4 .* capture=0 captured=1 ' "$log" &&
        grep -Eq '^TEST neutralstate frame=620 object=SignalFire .* owner=4 .* captured=1 ' "$log" &&
        [ "$(grep -Ec '^TEST skirmish-guard frame=620 index=[01] guarding=0$' "$log")" = 2 ] || {
            printf 'Missing flag ownership or escort release (%s)\n' "$phase"
            return 1
        }
        printf 'PASS targetless flag squad with %s capture orders and no escort guard survives reload and releases after capture (%s)\n' "$escorts" "$phase"
    fi
}
