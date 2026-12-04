#pragma once

#include "Capture.h"
#include "Sm.h"
#include "CaptureLayout.h"

#include <array>
#include <functional>
#include <vector>

namespace ShaderTrial
{

using Vec4 = std::array<float, 4>;

struct StageInput
{
	std::array<Vec4, 16> registers{};
	std::array<Vec4, 8> texcoords{};
};

struct StageOutput
{
	Vec4 position{0.0f, 0.0f, 0.0f, 1.0f};
	std::array<Vec4, 8> texcoords{};
	std::array<Vec4, 2> colors{};
	Vec4 color{};
	bool discarded = false;
};

using SampleFunction = std::function<Vec4(uint32_t sampler, float u, float v, float w)>;

StageOutput execute(const Shader &shader, const StageInput &input, const ConstantBlock &constants,
	const SampleFunction &sample);
StageInput vertexInput(const Shader &vs, const CapturedVertex &vertex);
Vec4 sampleImage(const CapturedSampler &sampler, float u, float v, float w);

struct Frame
{
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<float> rgba;
	std::vector<uint8_t> reliable;
	uint32_t unstable = 0;
	std::vector<uint8_t> routes;
	uint32_t depthTies = 0;
	uint32_t alphaTies = 0;
	uint32_t edgeTies = 0;
};

Frame renderReference(const Capture &capture, const Shader &vs, const Shader &ps, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height);

}
