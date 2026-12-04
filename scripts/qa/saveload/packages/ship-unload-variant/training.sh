if grep -Fxf "$package_dir/training-alone.txt" -q "$out/commands.txt"; then
    . "$package_dir/../ship-unload/training.sh"

    prepare() {
        cat "$package_dir/../ship-unload/training.txt"
        printf '%s\n' '244 snapshot-crc - - 0'
    }

    check() {
        if covers 244 && ! grep -q '^TEST snapshot frame=244 random=ABCE3B95 ' "$log"; then
            printf '%s\n' 'Expected frame 244 RNG CRC ABCE3B95 for the shifted run (stock A92BEF75).' >&2
            grep '^TEST snapshot frame=244 random=' "$log" >&2 || :
            return 1
        fi
        check_ship_unload
    }
fi
