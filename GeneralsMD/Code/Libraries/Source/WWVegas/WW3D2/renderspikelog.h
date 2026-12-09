#pragma once

#include <string>

namespace RenderSpikeLog
{
bool enabled();
void note(const char* kind, const char* name);
void endFrame(unsigned logicFrame, double drawMs, double gapMs);
std::string takeFrameLine(unsigned logicFrame, double drawMs, double gapMs);
void setThresholdMs(double thresholdMs);
}
