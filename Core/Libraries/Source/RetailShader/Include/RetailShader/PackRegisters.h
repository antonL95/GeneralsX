#pragma once

#include "RetailShader/Translator.h"

#include <algorithm>
#include <cstring>
#include <span>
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

inline void gatherRegisterSlots(std::span<const unsigned> slots, const float (*floats)[4],
	std::vector<float> &values, std::vector<uint8_t> *zeroUniforms = nullptr)
{
	values.resize(slots.size() * 4);
	float *out = values.data();
	for (const unsigned reg : slots)
	{
		std::memcpy(out, floats[reg], uniformRegisterBytes);
		out += 4;
		if (zeroUniforms)
			std::fill_n(zeroUniforms->begin() + reg * uniformRegisterBytes, uniformRegisterBytes, 0);
	}
}
}
