compare() {
    early=10
    [ "$save_frame" -ne "$early" ] || return 0
    nested=$out/early-save
    mkdir -p "$nested"
    PKGS1_STATE_DIR="$nested" sh "$package_dir/../../../test-save-load-crc.sh" --only early-save \
        "$PKGS1_BUILD_DIR" high-pass "$early" 20 > "$nested.log" 2>&1 || {
        tail -20 "$nested.log" >&2
        return 1
    }
    grep -E "^Compared [0-9]+ frames\. Differences 0$" "$nested.log" || {
        tail -20 "$nested.log" >&2
        return 1
    }
}
