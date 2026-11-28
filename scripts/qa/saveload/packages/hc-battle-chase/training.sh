check() {
    awk '
        $1 == "TEST" && $2 == "battle-chase" {
            for (i = 3; i <= NF; i++) {
                split($i, kv, "=")
                v[kv[1]] = kv[2]
            }
            frame = v["frame"] + 0
            seen[frame] = 1
            distAt[frame] = v["dist"] + 0
            targetAt[frame] = v["target"] + 0
            movingAt[frame] = v["moving"] + 0
            if (v["melee"] != 1 || v["guardRange"] < 287.0 || v["guardRange"] > 288.0 || v["chaseFrames"] != 225)
                badMeta = 1
        }
        END {
            if (badMeta) { print "Unexpected battle-chase guard metadata"; exit 1 }
            split("220 244 245 315", held, " ")
            for (i in held) {
                f = held[i]
                if (seen[f] && targetAt[f] == 0) { print "Frame", f, "lost target inside both leashes"; exit 1 }
            }
            if (seen[370] && (targetAt[370] == 0 || distAt[370] <= 250.0)) { print "Frame 370 failed to chase past 250:", targetAt[370], distAt[370]; exit 1 }
            if (seen[420] && (targetAt[420] != 0 || movingAt[420] != 1 || distAt[420] > 290.0)) { print "Frame 420 did not give up at the guard range:", targetAt[420], movingAt[420], distAt[420]; exit 1 }
            if (seen[475] && (targetAt[475] != 0 || distAt[475] >= 200.0)) { print "Frame 475 did not return toward the guard center:", targetAt[475], distAt[475]; exit 1 }
        }
    ' "$log"
}
