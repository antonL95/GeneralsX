#pragma once

#include "RetailShader/Translator.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace RetailShader
{
inline void packRegistersInto(const UniformLayout &layout, const float (*floats)[4], const int *booleans,
	const FixedState &fixed, std::vector<uint8_t> &bytes)
{
	uint32_t mask = 0;
	for (unsigned index = 0; index < boolConstantCount; ++index)
		if (booleans[index] != 0)
			mask |= 1u << index;
	bytes.assign(layout.bytes(), 0);
	std::memcpy(bytes.data(), floats, std::min<size_t>(layout.floatRegisters, floatConstantCount) * uniformRegisterBytes);
	std::memcpy(bytes.data() + layout.boolOffset(), &mask, sizeof(mask));
	std::memcpy(bytes.data() + layout.fixedOffset(), &fixed, sizeof(fixed));
}
}
