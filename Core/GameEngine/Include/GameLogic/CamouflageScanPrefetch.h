#pragma once

#include "Lib/BaseType.h"

class Object;
class SpecialPowerObjectFilter;

namespace CamouflageScanPrefetch
{
void run(Object *firstObject);
Bool hasObserver(const Object &observer, Int task, Real range, Bool friendliesOnly, const SpecialPowerObjectFilter *filter);
void endStep();
}
