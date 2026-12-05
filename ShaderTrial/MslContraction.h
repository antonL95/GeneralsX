#pragma once

#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{
struct ContractionComparison
{
	unsigned fusedBoth = 0;
	unsigned splitBoth = 0;
	unsigned onlyOwn = 0;
	unsigned onlyReference = 0;
	std::vector<std::string> differences;
	std::vector<std::string> unmatched;
};

std::optional<ContractionComparison> compareContraction(const std::string &own, const std::string &reference, std::string &error);

std::optional<std::string> splitFirstFusedProduct(const std::string &msl, std::string &error);
}
