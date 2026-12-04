#pragma once

#include "RetailShader/FixedDraw.h"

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

}
