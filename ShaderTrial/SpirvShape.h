#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{
std::optional<std::vector<uint32_t>> canonicalShape(const std::vector<uint32_t> &words, std::string &error);

struct ShapeComparison
{
	bool equal = false;
	unsigned selectsAgainstBranches = 0;
	std::string difference;
};

std::optional<ShapeComparison> compareShapes(const std::vector<uint32_t> &own, const std::vector<uint32_t> &reference, std::string &error);
}
