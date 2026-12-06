#include "W3DRetailWaterReflection.h"

namespace RetailFX
{

WaterReflectionImage::~WaterReflectionImage() = default;

bool WaterReflectionImage::prepare(void *, void *, const std::array<float, 4> &)
{
	return false;
}

}
