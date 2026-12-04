#pragma once

namespace TextureAudit
{
constexpr unsigned HiddenTimeoutSeconds = 600;

bool Hidden();
bool Wanted(unsigned frame);
void Start_Watchdog();
void Require_Hidden(const char *stage, bool layer, bool windowed, bool audio, bool mainHidden, bool deviceHidden);
}
