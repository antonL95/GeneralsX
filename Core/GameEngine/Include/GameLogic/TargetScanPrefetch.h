#pragma once

#include "Lib/BaseType.h"

class Object;
struct PartitionScanCandidates;

namespace TargetScanPrefetch
{
void reset();
void run(UnsignedInt frame);
void endStep();
const PartitionScanCandidates *take(const Object &me, Real range);
}
