check() {
    grep -q "melee-relay-probe" "$out/commands.txt" || return 0
    awk '
        $1 == "TEST" && $2 == "melee-relay" {
            for (i = 3; i <= NF; i++) { split($i, kv, "="); v[kv[1]] = kv[2] }
            key = v["frame"] " " v["horde"]
            line[v["frame"]] = line[v["frame"]] " " $0
            c[v["frame"]] = v["contact"]; hm[v["frame"]] = v["hordeMelee"]; mm[v["frame"]] = v["meleeMembers"]; am[v["frame"]] = v["attackMembers"]; t[v["frame"]] = v["target"]
            seen[v["frame"]] = 1
        }
        function fail(msg) { print msg; bad = 1 }
        END {
            if (seen[274] && hm[274] != 0) fail("Frame 274 battle horde melee before reaching its attacker")
            if (seen[286] && (hm[286] != 1 || c[286] != 0 || t[286] == 0)) fail("Frame 286 battle horde lacks melee status without contact:" line[286])
            if (seen[292] && (hm[292] != 1 || t[292] == 0)) fail("Frame 292 battle horde lacks melee status:" line[292])
            if (seen[301] && (c[301] != 1 || mm[301] != 0)) fail("Frame 301 relay horde should have contact and no melee members:" line[301])
            if (seen[303] && c[303] != 0) fail("Frame 303 relayed although no member of the touched horde is in the attack state:" line[303])
            if (seen[305] && (am[305] < 1 || mm[305] != 0)) fail("Frame 305 touched horde should have attack state members out of reach:" line[305])
            if (seen[306] && c[306] != 1) fail("Frame 306 did not relay although members of the touched horde are in the attack state:" line[306])
            if (seen[330] && (c[330] != 1 || mm[330] < 1)) fail("Frame 330 relay horde should have contact and melee members:" line[330])
            if (seen[331] && c[331] != 0) fail("Frame 331 relayed although the toucher target stands far from the touched horde and outside its target horde:" line[331])
            if (seen[419] && c[419] != 0) fail("Frame 419 contact without a relay or a touch:" line[419])
            if (seen[420] && c[420] != 0) fail("Frame 420 contact without a relay or a touch:" line[420])
            exit bad
        }
    ' "$log"
}
