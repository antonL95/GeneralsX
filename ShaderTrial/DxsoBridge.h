#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct DxsoBinding
{
	uint32_t binding;
	uint32_t descriptorType;
	uint32_t viewType;
	bool uniformSet;
	uint32_t set;
};

struct DxsoResult
{
	std::vector<uint32_t> spirv;
	std::vector<DxsoBinding> bindings;
	uint32_t pushConstantStages = 0;
	uint32_t pushConstantSize = 0;
	uint32_t inputMask = 0;
	uint32_t outputMask = 0;
};

std::optional<DxsoResult> compileDxso(const std::vector<uint32_t> &tokens, bool pixel, std::string &error);
uint32_t dxsoConstantSlot(bool pixel);
uint32_t dxsoImageSlot(bool pixel, uint32_t sampler);
uint32_t dxsoFloatOffset(bool pixel);
uint32_t dxsoLinkerSlot(uint32_t usage, uint32_t index);

}
