check() {
    grep -q "melee-relay-probe" "$out/commands.txt" || return 0
    awk '
        $1 == "TEST" && $2 == "melee-relay" {
            delete v
            for (i = 3; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] }
            n = ++count[v["frame"]]
            c[v["frame"], n] = v["contact"]; mm[v["frame"], n] = v["meleeMembers"]; am[v["frame"], n] = v["attackMembers"]; line[v["frame"]] = line[v["frame"]] " " $0
        }
        function fail(msg) { print msg; bad = 1 }
        END {
            if (count[301] && c[301, 1] != 1) fail("Frame 301 touched horde lacks contact with its own target:" line[301])
            if (count[330] && (c[330, 1] != 1 || mm[330, 1] < 1)) fail("Frame 330 touched horde lacks contact or melee members:" line[330])
            if (count[313] && (am[313, 1] < 1 || mm[313, 1] != 0)) fail("Frame 313 touched horde should have attack state members out of reach:" line[313])
            if (count[314] && c[314, 1] != 1) fail("Frame 314 did not relay although members of the touched horde are in the attack state:" line[314])
            if (count[331] && c[331, 1] != 0) fail("Frame 331 relayed although the touched horde fights a different target far from the toucher target:" line[331])
            if (count[331] && c[331, 2] != 1) fail("Frame 331 relay refused although the toucher target stands next to the touched horde:" line[331])
            if (count[419] && c[419, 1] != 1) fail("Frame 419 relayed contact expired early:" line[419])
            if (count[420] && c[420, 1] != 0) fail("Frame 420 relayed contact outlived three seconds:" line[420])
            exit bad
        }
    ' "$log"
}
