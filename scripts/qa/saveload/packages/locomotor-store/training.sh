check() {
    [ -f "$out/commands.txt" ] || return 1
    if ! grep -q ' create Player_1 P63StoreCached ' "$out/commands.txt"; then
        return 0
    fi
    for frame in 250 290 465; do
        covers "$frame" || continue
        awk -v frame="$frame" '
            $1 == "TEST" && $2 == "locomotor-store" && $3 == frame {
                print
                if ($4 == "P63StoreCached")
                    cached = $5 == 0 && (frame != 465 || ($6 > 1720 && $6 < 1740 && $7 > 2655 && $7 < 2675))
                if ($4 == "P63StoreControl")
                    control = $5 == 1 && (frame != 465 || ($6 > 1665 && $6 < 1685 && $7 > 2660 && $7 < 2670))
                if ($4 == "P63StoreLate")
                    late = $5 == 0 && (frame != 465 || ($6 > 1720 && $6 < 1740 && $7 > 2715 && $7 < 2730))
            }
            END { exit !(cached && control && late) }
        ' "$log" || return 1
    done
    for frame in 250 290; do
        covers "$frame" || continue
        awk -v frame="$frame" '
            $1 == "TEST" && $2 == "locomotor-store-fields" && $3 == frame {
                print
                if ($4 == "P63StoreKaradd") turn = $5 == "turnHS=60.0"
                if ($4 == "P63StoreMumakil") overlap = $6 == "overlap=1"
                if ($4 == "P63StoreClimber") scales = $7 == "scales=1"
                if ($4 == "P63StoreScorpion") smoothing = $8 == "smoothing=1"
            }
            END { exit !(turn && overlap && scales && smoothing) }
        ' "$log" || return 1
    done
    for frame in 325 345; do
        covers "$frame" || continue
        awk -v frame="$frame" '
            $1 == "TEST" && $2 == "steering" && $3 == frame && $4 == "P63StoreScorpion" {
                print
                speed = substr($9, 10) + 0
                if (frame == 325)
                    measured = speed > 0 && speed < 1 && $15 == "accel=1"
                else
                    measured = speed > 1 && $15 == "accel=0"
            }
            END { exit !measured }
        ' "$log" || return 1
    done
    if covers 353 && covers 355; then
        awk '
            $1 == "TEST" && $2 == "steering" && $3 >= 353 && $3 <= 355 {
                print
                speed = substr($9, 10) + 0
                facing = substr($6, 8) + 0
                if (speed <= 1.1 || (facing >= -0.12 && facing <= 0.12))
                    next
                highSpeedTurn = $13 == "leftHS=1" || $14 == "rightHS=1"
                if ($4 == "P63StoreKaradd") {
                    karadd = 1
                    unexpected = unexpected || highSpeedTurn
                }
                if ($4 == "P63StoreTurnControl" && highSpeedTurn)
                    control = 1
                if ($4 == "P63StoreThresholdControl") {
                    threshold = 1
                    unexpected = unexpected || highSpeedTurn
                }
            }
            END { exit !(karadd && control && threshold && !unexpected) }
        ' "$log" || return 1
    fi
}
