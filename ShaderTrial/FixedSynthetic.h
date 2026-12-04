#pragma once

#include "RetailShader/FixedDraw.h"

#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct SyntheticFixedDraw
{
	std::string name;
	RetailShader::FixedDrawState state;
};

std::vector<SyntheticFixedDraw> syntheticFixedDraws();
std::optional<RetailShader::FixedDrawState> withoutLeftoverTransforms(const RetailShader::FixedDrawState &state);

}
