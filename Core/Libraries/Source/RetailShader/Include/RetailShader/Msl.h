#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

struct MslResource
{
	uint32_t set = 0;
	uint32_t binding = 0;
	uint32_t index = 0;
	bool push = false;
};

struct MslOptions
{
	bool pixel = false;
	std::vector<MslResource> resources;
	bool compute = false;
};

struct MslShader
{
	std::string text;
	std::string entry;
};

MslOptions mslContract(bool pixel, uint32_t textureSlotMask);
std::optional<MslShader> mslFromSpirv(std::span<const uint32_t> spirv, const MslOptions &options, std::string &error);

}
