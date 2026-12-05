#pragma once

#include "RenderPipelineCache.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Render
{

constexpr std::uint32_t PipelineListFormat = 1;
constexpr std::uintmax_t PipelineListBytes = 4u << 20;

std::vector<std::uint8_t> Serialize_Pipeline_List(const std::vector<PipelineRecipe> &recipes, std::uint32_t contentVersion);
std::optional<std::vector<PipelineRecipe>> Deserialize_Pipeline_List(const std::vector<std::uint8_t> &bytes,
	std::uint32_t contentVersion, std::string &error);

bool Save_Pipeline_List(const std::filesystem::path &path, const std::vector<PipelineRecipe> &recipes,
	std::uint32_t contentVersion, std::string &error);
std::optional<std::vector<PipelineRecipe>> Load_Pipeline_List(const std::filesystem::path &path,
	std::uint32_t contentVersion, std::string &error);

}
