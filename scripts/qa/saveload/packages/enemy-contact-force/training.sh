check() {
    grep -q 'enemy-contact-force-probe' "$out/commands.txt" || return 0
    covers 250 || return 0
    if ! grep -Fx 'TEST enemy-contact-force 250 ground=1 eligible=1 contact=1 force=1 lateral=0' "$log"; then
        grep -F 'TEST enemy-contact-force 250 ' "$log" || :
        printf '%s\n' 'Expected eligible enemy contact without lateral acceleration'
        return 1
    fi
}
