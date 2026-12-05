#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

constexpr uint32_t probeGridWidth = 8;
constexpr uint32_t probeGridHeight = 8;
constexpr uint32_t probePositionLocation = 24;
constexpr uint32_t probeClipLocation = 25;
constexpr uint32_t probePointSizeLocation = 27;
constexpr uint32_t probeDepthOutput = 4;

struct VertexProbe
{
	bool clipDistances = false;
	bool pointSize = false;
};

bool probeVertex(std::vector<uint32_t> &code, VertexProbe &probe, float centerShiftX, float centerShiftY, std::string &error);
bool probePixel(std::vector<uint32_t> &code, uint32_t output, std::string &error);
std::optional<std::string> mutateArithmetic(std::vector<uint32_t> &code, bool ulp, unsigned skip = 0);

}
