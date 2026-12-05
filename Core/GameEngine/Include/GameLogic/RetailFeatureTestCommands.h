#pragma once

#include "Lib/BaseType.h"

class Object;
class ThingTemplate;

namespace RetailFeatureTestCommands
{
void recordUnitPurchase(const Object& producer, const ThingTemplate& unit, UnsignedInt withdrawn);
}
