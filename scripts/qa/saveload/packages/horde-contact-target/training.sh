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
            for (f = 302; f <= 328 && count[f] == 2; f++) {
                if (!first && am[f, 1] >= 1 && mm[f, 1] == 0) first = f
                if (!first && c[f, 2] != 0) fail("Frame " f " relayed before any member of the touched horde was in the attack state:" line[f])
                if (first && f == first + 1 && c[f, 2] != 1) fail("Frame " f " did not relay although members of the touched horde are in the attack state:" line[first] line[f])
                last = f
            }
            if (last == 328 && !first) fail("No frame from 302 to 328 has touched horde members in the attack state out of reach")
            if (count[331] && c[331, 1] != 0) fail("Frame 331 relayed although the touched horde fights a different target far from the toucher target:" line[331])
            if (count[331] && c[331, 2] != 1) fail("Frame 331 relay refused although the toucher target stands next to the touched horde:" line[331])
            if (count[419] && c[419, 1] != 1) fail("Frame 419 relayed contact expired early:" line[419])
            if (count[420] && c[420, 1] != 0) fail("Frame 420 relayed contact outlived three seconds:" line[420])
            exit bad
        }
    ' "$log"
}
