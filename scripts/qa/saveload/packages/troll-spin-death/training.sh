prepare() {
    awk 'BEGIN {
        for (frame = 207; frame <= 346; ++frame)
            print frame, "troll-spin-state PlyrCreeps GoblinCaveTroll 0"
        for (frame = 944; frame <= 946; ++frame)
            print frame, "troll-spin-state PlyrCreeps GoblinCaveTroll 0"
        for (frame = 1394; frame <= 1396; ++frame)
            print frame, "troll-spin-state PlyrCreeps GoblinCaveTroll 0"
    }'
}

check() {
    for sample in '206 GoblinCaveTroll 2425.0' '220 GoblinCaveTroll 0.0' '250 GoblinCaveTroll 0.0' \
        '357 TrollSpinFixtureVulnerable 2425.0' '359 TrollSpinFixtureVulnerable 75.0' \
        '361 TrollSpinFixtureVulnerable 2500.0'; do
        if covers "${sample%% *}"; then
            expect "TEST troll-spin hit $sample" || return 1
        fi
    done

    awk -v first="$first" -v end="$end" '
        BEGIN {
            pulse[232] = pulse[262] = pulse[286] = pulse[316] = 1
            unitDamage[262] = unitDamage[286] = 200
            buildingDamage[286] = buildingDamage[316] = 200
            unit = building = 2000
            for (frame = 208; frame <= 345; ++frame) {
                if (pulse[frame])
                    shot = frame - 1
                unit -= unitDamage[frame]
                building -= buildingDamage[frame]
                expectedShot[frame] = shot + 0
                expectedUnit[frame] = unit
                expectedBuilding[frame] = building
            }
        }
        function fail(message) {
            print "Troll spin " message " at frame " frame > "/dev/stderr"
            failed = 1
        }
        /^TEST troll-spin state / {
            frame = $4 + 0
            seen[frame]++
            for (i = 5; i <= NF; ++i) {
                split($i, pair, "=")
                state[pair[1]] = pair[2] + 0
            }
            if (frame >= 208 && frame <= 345) {
                if (!state["present"] || !state["spin"] || state["deadline"] != 345 ||
                    !state["targetable"] || state["dying"] || state["hp"] != 75 ||
                    state["death1"] || state["death2"])
                    fail("changed during rampage")
                if (state["shot"] != expectedShot[frame] || state["unit"] != expectedUnit[frame] ||
                    state["building"] != expectedBuilding[frame])
                    fail("weapon cadence or damage differed")
            }
            if (frame == 346) {
                if (!state["present"] || state["spin"] || state["deadline"] ||
                    state["targetable"] || !state["dying"] || state["hp"] ||
                    state["death1"] + state["death2"] != 1 ||
                    state["unit"] != 1200 || state["building"] != 1200)
                    fail("failed to enter slow death at the rampage deadline")
                corpseDeadline = state["death1"] ? 945 : 1395
            }
            if (frame == 359) {
                if (!state["spin"] || state["hp"] != 75)
                    fail("vulnerable control did not start rampage")
            }
            if (frame == 360 || frame == 362) {
                if (!state["present"] || state["spin"] || state["targetable"] || state["hp"] ||
                    state["death1"] + state["death2"] != 1)
                    fail("lethal hit did not kill the control")
            }
            if (corpseDeadline && (frame == 945 || frame == 946 || frame == 1395 || frame == 1396)) {
                if (state["present"] != (frame <= corpseDeadline) || state["unit"] != 1200 || state["building"] != 1200)
                    fail("corpse duration or post-death damage differed")
            }
        }
        END {
            for (frame = 207; frame <= 346; ++frame)
                if (frame >= first && frame <= end && seen[frame] != 1)
                    fail("missing or duplicate trace")
            split("359 360 362 945 946 1395 1396", samples)
            for (i in samples) {
                frame = samples[i] + 0
                if (frame >= first && frame <= end && seen[frame] != 1)
                    fail("missing or duplicate control or corpse sample")
            }
            exit failed
        }
    ' "$log"
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '/^TEST troll-spin / && $4 >= first' "$out/$phase.log" > "$out/troll-spin-$phase.txt"
    done
    diff -u "$out/troll-spin-continue.txt" "$out/troll-spin-resume.txt"
}
