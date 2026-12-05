check() {
    grep -Fxq "$(head -n 1 "$package_dir/training-alone.txt")" "$out/commands.txt" || return 0
    covers 650 || return 0
    awk -v farmExitX=2078 -v destinationX=2300 -v regroupFrames=75 '
        $1 == "TEST" && $2 == "horde" && $3 == "anchor" && $4 == 299 {
            anchor = $5
        }
        $1 == "TEST" && $2 == "horde" && $3 == "member" && $4 == 299 {
            riders[$5] = 1
            if ($7 == 4) trailingRider = $5
        }
        $1 == "TEST" && $2 == "pos" && $3 >= 300 {
            frame = $3
            if ($4 == anchor) {
                anchorX[frame] = $6
                anchorY[frame] = $7
                anchorMoving[frame] = $10 != 0
                if (!stopped && $6 >= destinationX && !anchorMoving[frame])
                    stopped = frame
            } else if ($4 in riders && !cleared[$4] && $6 >= farmExitX) {
                cleared[$4] = frame
                if (frame > lastClear) lastClear = frame
                if ($4 == trailingRider) {
                    trailingX = $6
                    trailingY = $7
                }
            }
            if ($4 == trailingRider) {
                riderMoving[frame] = $10 != 0
                riderX[frame] = $6
                if (!slotClear && $11 >= farmExitX) slotClear = frame
            }
        }
        END {
            for (frame = 389; frame < 400; ++frame) {
                if (riderMoving[frame]) {
                    fallbackFrame = frame
                    break
                }
            }
            fallbackKept = fallbackFrame && riderMoving[fallbackFrame + 1]
            printf "Farm fallback: rider %d moves at frame %d; still moving next frame=%d\n",
                trailingRider, fallbackFrame, fallbackKept
            advancesPastFallback = fallbackFrame && slotClear > fallbackFrame && riderX[slotClear] > riderX[fallbackFrame]
            printf "Farm catch-up: rider x=%.3f when its slot clears at frame %d, fallback x=%.3f\n",
                riderX[slotClear], slotClear, riderX[fallbackFrame]
            for (id in riders)
                if (cleared[id]) ++clearedCount
            frame = cleared[trailingRider]
            dx = trailingX - anchorX[frame]
            dy = trailingY - anchorY[frame]
            printf "Farm detour: rider %d crossed at frame %d, anchor moving=%d, distance=%.1f; %d riders crossed by %d, anchor stopped at %d\n",
                trailingRider, frame, anchorMoving[frame], sqrt(dx * dx + dy * dy), clearedCount, lastClear, stopped
            exit !(fallbackKept && advancesPastFallback && length(riders) == 10 && clearedCount == 10 && stopped && frame &&
                anchorMoving[frame] && lastClear <= stopped + regroupFrames)
        }
    ' "$log"
}
