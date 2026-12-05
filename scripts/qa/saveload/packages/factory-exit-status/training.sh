prepare() {
    grep -Fq '63 production-exit-queue Player_1 FactoryStatusHordeQueue ' "$out/commands.txt" || return 0
    awk 'BEGIN {
        for (frame = 90; frame <= 340; ++frame) {
            print frame, "factory-exit-status Player_1 FactoryStatusDefault 0"
            print frame, "factory-exit-status Player_1 FactoryStatusQueue 0"
            print frame, "factory-exit-status Player_1 FactoryStatusNoPath 0"
            print frame, "factory-exit-status Player_1 FactoryStatusHordeQueue 0"
            if (frame >= 185) {
                print frame, "factory-exit-status Player_1 FactoryStatusDefaultNoAI 0"
                print frame, "factory-exit-status Player_1 FactoryStatusDefaultStationary 0"
                print frame, "factory-exit-status Player_1 FactoryStatusSupply 0"
                print frame, "factory-exit-status Player_1 FactoryStatusSupply 1"
                print frame, "factory-exit-status Player_1 FactoryStatusNoContainPath 0"
                print frame, "factory-exit-status Player_1 FactoryStatusContainPath 0"
                print frame, "factory-exit-status Player_1 FactoryStatusSpawnPoint 0"
            }
        }
    }'
}

check() {
    grep -Fq '63 production-exit-queue Player_1 FactoryStatusHordeQueue ' "$out/commands.txt" || return 0
    awk '
        BEGIN {
            expected["FactoryStatusDefaultNoAI 0"] = "Default without AI"
            expected["FactoryStatusDefaultStationary 1"] = "Default with nonmobile AI"
            expected["FactoryStatusSupply 0"] = "SupplyCenter without AI"
            expected["FactoryStatusSupply 1"] = "SupplyCenter with nonmobile AI"
            expected["FactoryStatusNoContainPath 1"] = "OpenContain without an exit path"
            expected["FactoryStatusSpawnPoint 1"] = "SpawnPoint"
        }
        $1 == "TEST" && $2 == "factory-exit-status" {
            frame = $3; factory = $4; id = $5; role = $6; marked = $7; path = $8
            if (factory == "FactoryStatusContainPath") {
                if ($11 && marked) containMarked = 1
                if (frame == 340 && !marked && !$11) containCleared = 1
                next
            }
            key = factory " " $9
            if (key in expected) {
                if (!marked || path || (factory == "FactoryStatusSpawnPoint" && !$10))
                    invalid[key]++
                if (frame == 340) retained[key]++
                next
            }
            if (role == "anchor" || factory == "FactoryStatusNoPath") {
                if (role == "anchor") anchors++
                else noPath++
                if (marked || path) unexpected++
                next
            }
            if (path && marked) {
                if (role == "member") memberMarked[id] = 1
                else if (factory == "FactoryStatusDefault") defaultMarked++
                else if (factory == "FactoryStatusQueue" && frame < 140) interruptMarked++
            }
            if (path != marked) mismatched++
            if (!path && !marked) {
                if (role == "member" && id in memberMarked) memberCleared++
                else if (factory == "FactoryStatusDefault" && defaultMarked) defaultCleared++
                else if (factory == "FactoryStatusQueue" && frame == 141) interruptCleared++
            }
        }
        END {
            for (key in expected) {
                if (!retained[key] || invalid[key]) {
                    print "Missing or unexpected retained mark: " expected[key]
                    failed = 1
                } else {
                    print "PASS retained LEAVING_FACTORY mark: " expected[key]
                }
            }
            if (!containMarked || !containCleared) {
                print "Expected the OpenContain exit route to mark and release its product"
                failed = 1
            } else {
                print "PASS OpenContain exit with a route clears its mark"
            }
            if (!anchors || !noPath || unexpected || mismatched || !memberCleared ||
                !defaultMarked || !defaultCleared || !interruptMarked || !interruptCleared) {
                print "Factory exit lifecycle failed: anchors=" anchors ", noPath=" noPath ", unexpected=" unexpected ", path/status mismatches=" mismatched ", member cleared=" memberCleared ", default marked=" defaultMarked ", default cleared=" defaultCleared ", interrupt marked=" interruptMarked ", interrupt cleared=" interruptCleared
                exit 1
            }
            if (failed) exit 1
            print "PASS factory exit marks and clears products and members"
        }
    ' "$log" || return 1
}
