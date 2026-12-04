#pragma once

#include "RetailShader/FixedDraw.h"

#include <string>

namespace ShaderTrial
{

std::string describeFixedVertex(const RetailShader::FixedDrawState &state, bool pixelFixed);
std::string describeFixedPixel(const RetailShader::FixedDrawState &state);
std::string describeFog(const RetailShader::FixedDrawState &state);
std::string describeAlphaTest(const RetailShader::FixedDrawState &state);

}
