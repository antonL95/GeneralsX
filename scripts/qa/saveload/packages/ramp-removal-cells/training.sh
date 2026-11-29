check() {
    if covers 183; then
        expect 'TEST ramp-cells frame=183 name=RampCellsRemove marked=11 obstacles=69 own=42 hash=E5E2FC17'
        expect 'TEST ramp-cells frame=183 name=RampCellsAdd marked=12 obstacles=40 own=19 hash=AD438D86'
    fi
    if covers 189; then
        expect 'TEST ramp-cells frame=189 name=RampCellsRemove marked=0 obstacles=80 own=42 hash=40063174'
    fi
}

compare() {
    for phase in continue resume; do
        awk -v cutoff="$save_frame" '
            ($2 == "ramp-cells" || $2 == "ramp-cells-marked") && substr($3, 7) + 0 > cutoff { print }
            $2 ~ /^wall-ramp-(unit|node|goal)$/ && substr($3, 7) + 0 > cutoff { print }
        ' "$out/$phase.log" > "$out/ramp-removal-cells-$phase.txt"
    done
    [ -s "$out/ramp-removal-cells-continue.txt" ] || { echo "No ramp-removal-cells probes after the save"; return 1; }
    diff -u "$out/ramp-removal-cells-continue.txt" "$out/ramp-removal-cells-resume.txt"
}
