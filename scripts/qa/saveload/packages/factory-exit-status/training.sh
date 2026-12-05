prepare() {
    grep -Fq '63 production-exit-queue Player_1 FactoryStatusHordeQueue ' "$out/commands.txt" || return 0
    awk 'BEGIN {
        for (frame = 90; frame <= 340; ++frame) {
            print frame, "factory-exit-status Player_1 FactoryStatusDefault 0"
            print frame, "factory-exit-status Player_1 FactoryStatusQueue 0"
            print frame, "factory-exit-status Player_1 FactoryStatusNoPath 0"
            print frame, "factory-exit-status Player_1 FactoryStatusHordeQueue 0"
        }
    }'
}

check() {
    grep -Fq '63 production-exit-queue Player_1 FactoryStatusHordeQueue ' "$out/commands.txt" || return 0
    awk '
        $1 == "TEST" && $2 == "factory-exit-status" {
            frame = $3; factory = $4; id = $5; role = $6; marked = $7; path = $8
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
            if (!anchors || !noPath || unexpected || mismatched || !memberCleared ||
                !defaultMarked || !defaultCleared || !interruptMarked || !interruptCleared) {
                print "Factory exit lifecycle failed: anchors=" anchors ", noPath=" noPath ", unexpected=" unexpected ", path/status mismatches=" mismatched ", member cleared=" memberCleared ", default marked=" defaultMarked ", default cleared=" defaultCleared ", interrupt marked=" interruptMarked ", interrupt cleared=" interruptCleared
                exit 1
            }
            print "PASS factory exit marks and clears products and members"
        }
    ' "$log" || return 1
    expect 'TEST factory-exit-recruit 330 leaving=0 recruitable=1' || return 1
}
