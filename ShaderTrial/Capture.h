#pragma once

#include "RetailShader/FixedDraw.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct Image
{
	uint32_t width = 1;
	uint32_t height = 1;
	uint32_t depth = 1;
	bool volume = false;
	uint32_t format = 0;
	std::vector<uint8_t> rgba{255, 255, 255, 255};
};

struct CapturedSampler
{
	uint32_t slot = 0;
	std::vector<std::pair<uint32_t, uint32_t>> states;
	Image image;
	bool substituted = false;
};

struct CapturedVertex
{
	float position[3];
	float normal[3];
	float tangent[3];
	float bitangent[3];
	float uv[2];
	float uv1[2];
	uint32_t color;
};

struct Capture
{
	std::vector<uint32_t> vs;
	std::vector<uint32_t> ps;
	std::array<std::array<float, 4>, 256> vsFloats{};
	std::array<int32_t, 16> vsBooleans{};
	std::array<std::array<float, 4>, 256> psFloats{};
	uint32_t viewportWidth = 0;
	uint32_t viewportHeight = 0;
	uint32_t alphaTest = 0;
	uint32_t alphaRef = 0;
	uint32_t alphaBlend = 0;
	uint32_t srcBlend = 0;
	uint32_t dstBlend = 0;
	uint32_t twoSided = 0;
	std::vector<CapturedVertex> vertices;
	std::vector<uint32_t> indices;
	std::vector<CapturedSampler> samplers;
	std::string label;
};

struct FixedCapture
{
	std::string label;
	uint32_t primitive = 0;
	uint32_t fvf = 0;
	uint32_t stride = 0;
	std::vector<uint8_t> vertices;
	std::vector<uint32_t> indices;
	RetailShader::FixedDrawState state;
	std::vector<uint32_t> ps;
	std::array<std::array<float, 4>, 8> psConstants{};
	std::vector<CapturedSampler> samplers;
};

std::optional<Capture> readCapture(const std::string &path, std::string &error);
std::optional<FixedCapture> readFixedCapture(const std::string &path, std::string &error);
bool isFixedCapture(const std::string &path);

}
