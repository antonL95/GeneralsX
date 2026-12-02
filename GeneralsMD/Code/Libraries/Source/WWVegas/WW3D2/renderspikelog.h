#pragma once

namespace RenderSpikeLog
{
bool enabled();
void note(const char* kind, const char* name);
void endFrame(unsigned logicFrame, double drawMs, double gapMs);
}
