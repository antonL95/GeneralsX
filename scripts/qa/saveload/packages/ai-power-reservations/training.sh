prepare() {
    grep -q ' AiReserveHolder ' "$out/commands.txt" || return 0
    for file in start resume; do
        cat >> "$out/$file.gdb" <<'GDB'
set environment GENERALSX_RETAIL_SKIRMISH_AI brutal
tbreak GameInfo::closeOpenSlots
commands
    silent
    set variable this->m_slot[1]->m_state = SLOT_RETAIL_BRUTAL_AI
    continue
end
GDB
    done
}

check() {
    if covers 965; then
        expect 'TEST powers-fire-state frame=965 template=AiReserveHolder alive=1 ready=0' || return 1
        expect 'TEST powers-fire-state frame=965 template=AiReserveMarker alive=1' || return 1
    fi
    if covers 1180; then
        expect 'TEST powers-fire-state frame=1180 template=AiReserveWaiter alive=1 ready=1' || return 1
        expect 'TEST powers-fire-state frame=1180 template=AiReserveMarker alive=1' || return 1
    fi
    if covers 1400; then
        expect 'TEST powers-fire-state frame=1400 template=AiReserveWaiter alive=1 ready=0' || return 1
        expect 'TEST powers-fire-state frame=1400 template=AiReserveMarker alive=2' || return 1
    fi
}
