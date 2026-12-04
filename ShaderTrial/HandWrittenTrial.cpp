#include "Big.h"
#include "Capture.h"
#include "Compare.h"
#include "CoverageMetal.h"
#include "DxsoBridge.h"
#include "GpuRun.h"
#include "SpirvPatch.h"

#include "RetailShader/Bytecode.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Msl.h"
#include "RetailShader/Spirv.h"
#include "RetailShader/Translator.h"

#include <spirv-tools/libspirv.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{

using namespace RetailShader;
namespace ST = ShaderTrial;

constexpr uint32_t targetWidth = 64;
constexpr uint32_t targetHeight = 64;
constexpr uint32_t intConstants = 16;
constexpr uint32_t specStateBinding = 31;
constexpr uint32_t specStateBytes = 60;
constexpr uint32_t clipPlaneBinding = 3;
constexpr uint32_t clipPlaneBytes = 96;
constexpr uint32_t sharedPixelBinding = 12;
constexpr uint32_t sharedPixelBytes = 384;
constexpr uint32_t pushBytes = 52;
constexpr uint32_t pushAlphaRefOffset = 24;
constexpr uint32_t alphaCompareShift = 21;
constexpr uint32_t projectionTypeShift = 21;
constexpr double maxTolerance = 4.0 / 255.0;

constexpr uint32_t terrainShadowDepthTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000005, 0x83010001, 0x80000000, 0xa0000000,
	0x00000005, 0x83010001, 0x80000001, 0xa0000000,
	0x00000005, 0x82010001, 0x80000001, 0xa0550000,
	0x00000013, 0x80020000, 0x80000001,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0xa0000000,
	0x0000ffff
};

constexpr uint32_t terrainShadowCutoutDepthTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000005, 0x83010002, 0x80000000, 0xa0000000,
	0x00000005, 0x83010002, 0x80000002, 0xa0000000,
	0x00000005, 0x82010002, 0x80000002, 0xa0550000,
	0x00000013, 0x80020000, 0x80000002,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0x80ff0001,
	0x0000ffff
};

constexpr uint32_t terrainShadowReceiveTokens[] = {
	0xffff0104,
	0x00000040, 0x80070004, 0xb0e40000,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000042, 0x800f0002, 0xb0e40002,
	0x00000042, 0x800f0003, 0xb0e40003,
	0x00000005, 0x80030005, 0x80e40004, 0xa0000002,
	0x00000013, 0x80030005, 0x80e40005,
	0x00000003, 0x80040004, 0x80aa0004, 0xa0550000,
	0x00000004, 0x80010000, 0x80550000, 0xa0000000, 0x80000000,
	0x00000004, 0x80010001, 0x80550001, 0xa0000000, 0x80000001,
	0x00000004, 0x80010002, 0x80550002, 0xa0000000, 0x80000002,
	0x00000004, 0x80010003, 0x80550003, 0xa0000000, 0x80000003,
	0x00000003, 0x80010000, 0x80aa0004, 0x80000000,
	0x00000003, 0x80010001, 0x80aa0004, 0x80000001,
	0x00000003, 0x80010002, 0x80aa0004, 0x80000002,
	0x00000003, 0x80010003, 0x80aa0004, 0x80000003,
	0x0000fffd,
	0x00000058, 0x80010000, 0x80000000, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010001, 0x80000001, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010002, 0x80000002, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010003, 0x80000003, 0xa0aa0000, 0xa0ff0000,
	0x00000012, 0x80010000, 0x80000005, 0x80000001, 0x80000000,
	0x00000012, 0x80010002, 0x80000005, 0x80000003, 0x80000002,
	0x00000012, 0x80010000, 0x80550005, 0x80000002, 0x80000000,
	0x00000004, 0x80070000, 0x80000000, 0xa0e40001, 0xa0ff0001,
	0x0000ffff
};

constexpr uint32_t bloomExtractTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e991687, 0x3f1645a2, 0x3de978d5, 0x00000000,
	0x00000051, 0xa00f0001, 0x3f333333, 0x3f333333, 0x3f333333, 0x00000000,
	0x00000051, 0xa00f0002, 0x40000000, 0x40000000, 0x40000000, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000008, 0x80070001, 0xb0e40000, 0xa0e40000,
	0x00000003, 0x80170001, 0x80e40001, 0xa0e40001,
	0x00000005, 0x80070000, 0xb0e40000, 0x80e40001,
	0x00000005, 0x80070000, 0x80e40000, 0xa0e40002,
	0x40000001, 0x80080000, 0xa0e40002,
	0x0000ffff
};

constexpr uint32_t bloomBlur4TapTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e800000, 0x3e800000, 0x3e800000, 0x3e800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000002, 0x800f0000, 0xb0e40000, 0xb0e40001,
	0x00000002, 0x800f0001, 0xb0e40002, 0xb0e40003,
	0x00000002, 0x800f0000, 0x80e40000, 0x80e40001,
	0x00000005, 0x800f0000, 0x80e40000, 0xa0e40000,
	0x0000ffff
};

constexpr uint32_t bloomCompositeHdrTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3f266666, 0x3f266666, 0x3f266666, 0x3f800000,
	0x00000051, 0xa00f0001, 0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000004, 0x80070000, 0xb0e40001, 0xa0e40000, 0xb0e40000,
	0x00000005, 0x80070001, 0x80e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000005, 0x80070000, 0x80e40000, 0x80e40001,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t postCopyTokens[] = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000001, 0x800f0000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t bloomCompositeTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3f266666, 0x3f266666, 0x3f266666, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000004, 0x80170000, 0xb0e40001, 0xa0e40000, 0xb0e40000,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t toneMapOnlyTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0001, 0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000005, 0x80070001, 0xb0e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000005, 0x80070000, 0xb0e40000, 0x80e40001,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t postFxaaTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e991687, 0x3f1645a2, 0x3de978d5, 0x00000000,
	0x00000051, 0xa00f0001, 0x3eaaaaaf, 0x3eaaaaaf, 0x3eaaaaaf, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000002, 0x800f0000, 0xb0e40001, 0xb0e40002,
	0x00000002, 0x800f0000, 0x80e40000, 0xb0e40003,
	0x00000005, 0x800f0000, 0x80e40000, 0xa0e40001,
	0x00000003, 0x800f0001, 0xb0e40001, 0xb0e40003,
	0x00000008, 0x80070001, 0x80e40001, 0xa0e40000,
	0x00000012, 0x80070000, 0x80e40001, 0x80e40000, 0xb0e40000,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t glowBlur4TapTokens[] = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000005, 0x800f0000, 0xb0e40000, 0xa0e40000,
	0x00000004, 0x800f0000, 0xb0e40001, 0xa0e40001, 0x80e40000,
	0x00000004, 0x800f0000, 0xb0e40002, 0xa0e40002, 0x80e40000,
	0x00000004, 0x800f0000, 0xb0e40003, 0xa0e40003, 0x80e40000,
	0x0000ffff
};

constexpr uint32_t colorLookupAtlasTokens[] = {
	0xffff0104,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000004, 0x83040001, 0x80aa0000, 0xa0000000, 0xa0550000,
	0x00000005, 0x82040001, 0x80aa0001, 0xa0000000,
	0x00000013, 0x80040003, 0x80aa0001,
	0x00000003, 0x80040001, 0x80aa0001, 0x80aa0003,
	0x00000004, 0x80010001, 0x80000000, 0xa0000001, 0xa0550001,
	0x00000004, 0x80010001, 0x80aa0001, 0xa0000002, 0x80000001,
	0x00000001, 0x80060001, 0x80550000,
	0x00000002, 0x80070002, 0x80e40001, 0xa0e40002,
	0x0000fffd,
	0x00000042, 0x800f0001, 0x80e40001,
	0x00000042, 0x800f0002, 0x80e40002,
	0x00000012, 0x80070001, 0x80aa0003, 0x80e40002, 0x80e40001,
	0x00000012, 0x80070000, 0xa0ff0002, 0x80e40001, 0x80e40000,
	0x00000001, 0x80080000, 0xa0ff0000,
	0x0000ffff
};

constexpr uint32_t waterReflectionTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0001, 0x3eaaaaab, 0x3eaaaaab, 0x3eaaaaab, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000008, 0x80070001, 0xb0e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000002, 0x80070001, 0x80e40001, 0x80e40001,
	0x00000002, 0x80070001, 0x80e40001, 0x80e40001,
	0x00000005, 0x80070000, 0x80e40001, 0xa0e40000,
	0x00000001, 0x80070000, 0x86e40000,
	0x40000001, 0x80080000, 0xa0e40000,
	0x0000ffff
};

uint32_t typeBits(uint32_t type)
{
	return 0x80000000u | ((type & 7u) << 28) | ((type & 0x18u) << 8);
}

uint32_t dstToken(uint32_t type, uint32_t index, uint32_t mask = 0xf)
{
	return typeBits(type) | (mask << 16) | index;
}

uint32_t srcToken(uint32_t type, uint32_t index, uint32_t swizzle = 0xe4)
{
	return typeBits(type) | (swizzle << 16) | index;
}

uint32_t opToken(uint32_t opcode, uint32_t length)
{
	return opcode | (length << 24);
}

uint32_t usageToken(uint32_t value, uint32_t index = 0)
{
	return 0x80000000u | value | (index << 16);
}

std::vector<uint32_t> quadVertexShader()
{
	return {
		0xfffe0200u,
		opToken(OpDcl, 2), usageToken(UsagePosition, 0), dstToken(RegInput, 0),
		opToken(OpDcl, 2), usageToken(UsageTexcoord, 0), dstToken(RegInput, 1),
		opToken(OpDcl, 2), usageToken(UsageTexcoord, 1), dstToken(RegInput, 2),
		opToken(OpDcl, 2), usageToken(UsageTexcoord, 2), dstToken(RegInput, 3),
		opToken(OpDcl, 2), usageToken(UsageTexcoord, 3), dstToken(RegInput, 4),
		opToken(OpDcl, 2), usageToken(UsageColor, 0), dstToken(RegInput, 5),
		opToken(OpMov, 2), dstToken(RegRasterOut, 0), srcToken(RegInput, 0),
		opToken(OpMov, 2), dstToken(RegTexcoordOut, 0), srcToken(RegInput, 1),
		opToken(OpMov, 2), dstToken(RegTexcoordOut, 1), srcToken(RegInput, 2),
		opToken(OpMov, 2), dstToken(RegTexcoordOut, 2), srcToken(RegInput, 3),
		opToken(OpMov, 2), dstToken(RegTexcoordOut, 3), srcToken(RegInput, 4),
		opToken(OpMov, 2), dstToken(RegAttrOut, 0), srcToken(RegInput, 5),
		0x0000ffffu
	};
}

struct QuadVertex
{
	float pos[4];
	float t0[4];
	float t1[4];
	float t2[4];
	float t3[4];
	uint32_t color;
};

struct WaveVertex
{
	float pos[3];
	uint32_t color;
	float uv[2];
};

ST::Image makeSyntheticTexture(uint32_t seed)
{
	ST::Image image;
	image.width = 32;
	image.height = 32;
	image.rgba.resize(image.width * image.height * 4);
	for (uint32_t y = 0; y < image.height; ++y)
	{
		for (uint32_t x = 0; x < image.width; ++x)
		{
			const float u = (float(x) + 0.5f) / float(image.width);
			const float v = (float(y) + 0.5f) / float(image.height);
			const float r = std::clamp(0.15f + 0.75f * u + 0.1f * std::sin(v * 6.28318f + float(seed)), 0.0f, 1.0f);
			const float g = std::clamp(0.20f + 0.65f * v + 0.12f * std::cos(u * 6.28318f + float(seed) * 1.7f), 0.0f, 1.0f);
			const float b = std::clamp(0.30f + 0.50f * (1.0f - u * v) + 0.15f * std::sin((u + v) * 9.0f + float(seed)), 0.0f, 1.0f);
			const float a = std::clamp(0.10f + 0.85f * (0.5f + 0.5f * std::sin((u * 2.3f - v * 1.9f) * 6.28318f + float(seed))),
				0.0f, 1.0f);
			const size_t idx = (static_cast<size_t>(y) * image.width + x) * 4;
			image.rgba[idx + 0] = static_cast<uint8_t>(r * 255.0f + 0.5f);
			image.rgba[idx + 1] = static_cast<uint8_t>(g * 255.0f + 0.5f);
			image.rgba[idx + 2] = static_cast<uint8_t>(b * 255.0f + 0.5f);
			image.rgba[idx + 3] = static_cast<uint8_t>(a * 255.0f + 0.5f);
		}
	}
	return image;
}

ST::CapturedSampler makeSampler(uint32_t slot, uint32_t seed, bool clamp = true)
{
	ST::CapturedSampler sampler;
	sampler.slot = slot;
	sampler.image = makeSyntheticTexture(seed);
	if (clamp)
	{
		sampler.states.push_back({1, 3});
		sampler.states.push_back({2, 3});
	}
	return sampler;
}

std::vector<uint8_t> quadStreamBytes(bool projectedStage0)
{
	const float w0 = projectedStage0 ? 1.5f : 1.0f;
	const float w1 = projectedStage0 ? 2.2f : 1.0f;
	const float w2 = projectedStage0 ? 1.8f : 1.0f;
	const float w3 = projectedStage0 ? 2.5f : 1.0f;
	const QuadVertex vertices[4] = {
		{{-1.0f, -1.0f, 0.5f, 1.0f}, {0.10f * w0, 0.15f * w0, 0.25f, w0}, {0.12f, 0.14f, 0.0f, 1.0f},
			{0.18f, 0.11f, 0.0f, 1.0f}, {0.22f, 0.19f, 0.0f, 1.0f}, 0xffcc8844u},
		{{1.0f, -1.0f, 0.5f, 1.0f}, {0.90f * w1, 0.15f * w1, 0.45f, w1}, {0.88f, 0.16f, 0.0f, 1.0f},
			{0.82f, 0.21f, 0.0f, 1.0f}, {0.78f, 0.29f, 0.0f, 1.0f}, 0xff66bb99u},
		{{1.0f, 1.0f, 0.5f, 1.0f}, {0.85f * w2, 0.88f * w2, 0.75f, w2}, {0.84f, 0.86f, 0.0f, 1.0f},
			{0.79f, 0.81f, 0.0f, 1.0f}, {0.75f, 0.79f, 0.0f, 1.0f}, 0xff4477eeu},
		{{-1.0f, 1.0f, 0.5f, 1.0f}, {0.12f * w3, 0.85f * w3, 0.55f, w3}, {0.16f, 0.84f, 0.0f, 1.0f},
			{0.21f, 0.78f, 0.0f, 1.0f}, {0.25f, 0.74f, 0.0f, 1.0f}, 0xffee5588u}
	};
	std::vector<uint8_t> bytes(sizeof(vertices));
	std::memcpy(bytes.data(), vertices, sizeof(vertices));
	return bytes;
}

std::vector<ST::VertexAttribute> quadAttributes()
{
	return {
		{0, 0, ST::AttributeFormat::Float4, static_cast<uint32_t>(offsetof(QuadVertex, pos))},
		{1, 0, ST::AttributeFormat::Float4, static_cast<uint32_t>(offsetof(QuadVertex, t0))},
		{2, 0, ST::AttributeFormat::Float4, static_cast<uint32_t>(offsetof(QuadVertex, t1))},
		{3, 0, ST::AttributeFormat::Float4, static_cast<uint32_t>(offsetof(QuadVertex, t2))},
		{4, 0, ST::AttributeFormat::Float4, static_cast<uint32_t>(offsetof(QuadVertex, t3))},
		{5, 0, ST::AttributeFormat::Color, static_cast<uint32_t>(offsetof(QuadVertex, color))}
	};
}

std::vector<uint8_t> waveStreamBytes()
{
	const WaveVertex vertices[4] = {
		{{-0.9f, -0.9f, 0.4f}, 0xd0e0b090u, {0.1f, 0.1f}},
		{{0.9f, -0.9f, 0.4f}, 0xb090d0e0u, {0.9f, 0.1f}},
		{{0.9f, 0.9f, 0.6f}, 0xe0a0c0ffu, {0.9f, 0.9f}},
		{{-0.9f, 0.9f, 0.6f}, 0xc0ffd0a0u, {0.1f, 0.9f}}
	};
	std::vector<uint8_t> bytes(sizeof(vertices));
	std::memcpy(bytes.data(), vertices, sizeof(vertices));
	return bytes;
}

std::vector<ST::VertexAttribute> waveAttributes()
{
	return {
		{0, 0, ST::AttributeFormat::Float3, static_cast<uint32_t>(offsetof(WaveVertex, pos))},
		{1, 0, ST::AttributeFormat::Color, static_cast<uint32_t>(offsetof(WaveVertex, color))},
		{2, 0, ST::AttributeFormat::Float2, static_cast<uint32_t>(offsetof(WaveVertex, uv))}
	};
}

struct TrialCase
{
	std::string name;
	std::vector<uint32_t> vsTokens;
	std::vector<uint32_t> psTokens;
	bool checkVsHandWritten = false;
	std::vector<uint8_t> vertexBytes;
	uint32_t vertexStride = 0;
	std::vector<ST::VertexAttribute> attributes;
	std::vector<ST::CapturedSampler> samplers;
	Constants vsConstants{};
	Constants psConstants{};
	bool alphaTest = false;
	CompareFunction alphaFunc = CompareFunction::Always;
	uint32_t alphaRef = 0;
	uint32_t projectedMask = 0;
	bool hasBumpStage1 = false;
	std::array<float, 4> bumpMatrix1{0.0f, 0.0f, 0.0f, 0.0f};
};

std::vector<uint8_t> dxsoConstantBuffer(const RetailShader::Shader &shader, const Constants &constants, uint32_t floatCount)
{
	std::vector<uint8_t> bytes(ST::dxsoFloatOffset(shader.pixel) + floatCount * 16u, 0);
	auto *ints = reinterpret_cast<int32_t *>(bytes.data());
	auto *values = reinterpret_cast<float *>(bytes.data() + ST::dxsoFloatOffset(shader.pixel));
	for (uint32_t i = 0; i < floatCount; ++i)
		std::memcpy(values + i * 4, constants.c[i], 16);
	for (const auto &instruction : shader.code)
	{
		const uint32_t index = instruction.destination.index;
		if (instruction.opcode == OpDef && index < floatCount)
			std::memcpy(values + index * 4, instruction.literal.data(), 16);
		if (instruction.opcode == OpDefi && index < intConstants)
			std::memcpy(ints + index * 4, instruction.literal.data(), 16);
	}
	return bytes;
}

bool validateSpirv(const std::vector<uint32_t> &spirv, std::string &error)
{
	spvtools::SpirvTools validator(SPV_ENV_VULKAN_1_3);
	validator.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
		if (error.empty())
			error = text;
	});
	return validator.Validate(spirv);
}

std::optional<ST::GpuProgram> buildOwnProgram(const TrialCase &test, bool metal, const std::filesystem::path &folder,
	std::string &error)
{
	auto vs = test.checkVsHandWritten ? handWrittenShader(test.vsTokens, error) : translate(test.vsTokens, Options{}, error);
	if (!vs)
	{
		if (error.empty())
			error = "handWrittenShader missed vertex shader";
		return std::nullopt;
	}
	auto ps = handWrittenShader(test.psTokens, error);
	if (!ps)
	{
		if (error.empty())
			error = "handWrittenShader missed pixel shader";
		return std::nullopt;
	}
	auto vsSpirv = spirvFromGlsl(vs->text, false, error);
	if (!vsSpirv || !validateSpirv(*vsSpirv, error))
		return std::nullopt;
	auto psSpirv = spirvFromGlsl(ps->text, true, error);
	if (!psSpirv || !validateSpirv(*psSpirv, error))
		return std::nullopt;
	vs->spirv = std::move(*vsSpirv);
	ps->spirv = std::move(*psSpirv);

	std::ofstream(folder / (test.name + "-vs.glsl")) << vs->text;
	std::ofstream(folder / (test.name + "-ps.glsl")) << ps->text;

	Constants psConst = test.psConstants;
	psConst.setAlphaTest(test.alphaTest, test.alphaFunc, test.alphaRef);
	if (test.hasBumpStage1)
		for (unsigned i = 0; i < 4; ++i)
			psConst.fixed.bumpMatrix[1][i] = test.bumpMatrix1[i];

	ST::GpuProgram program;
	program.attributes = test.attributes;
	program.stream = ST::VertexStream{test.vertexBytes, test.vertexStride};
	program.buffers.push_back({true, false, glslVertexConstantBinding, mslVertexConstantBuffer, 0,
		test.vsConstants.pack(uniformLayout(vs->interface))});
	program.buffers.push_back({false, true, glslPixelConstantBinding, 0, mslPixelConstantBuffer,
		psConst.pack(uniformLayout(ps->interface))});
	program.samplerSpirvBase = glslPixelTextureBinding;

	if (!metal)
	{
		program.vertexEntry = vs->entry;
		program.pixelEntry = ps->entry;
		program.vertexSpirv = std::move(vs->spirv);
		program.pixelSpirv = std::move(ps->spirv);
		return program;
	}

	const auto vsMsl = mslFromSpirv(vs->spirv, mslContract(vs->interface), error);
	if (!vsMsl || !ST::compileMsl(vsMsl->text, error))
		return std::nullopt;
	const auto psMsl = mslFromSpirv(ps->spirv, mslContract(ps->interface), error);
	if (!psMsl || !ST::compileMsl(psMsl->text, error))
		return std::nullopt;
	std::ofstream(folder / (test.name + "-vs.metal")) << vsMsl->text;
	std::ofstream(folder / (test.name + "-ps.metal")) << psMsl->text;
	program.vertexEntry = vsMsl->entry;
	program.pixelEntry = psMsl->entry;
	program.vertexMsl = vsMsl->text;
	program.pixelMsl = psMsl->text;
	return program;
}

std::optional<ST::GpuProgram> buildDxsoProgram(const TrialCase &test, bool metal, std::string &error)
{
	const auto decodedVs = RetailShader::decode(test.vsTokens, error);
	const auto decodedPs = decodedVs ? RetailShader::decode(test.psTokens, error) : std::nullopt;
	if (!decodedVs || !decodedPs)
		return std::nullopt;
	auto vertex = ST::compileDxso(test.vsTokens, false, error);
	if (!vertex)
		return std::nullopt;
	auto pixel = ST::compileDxso(test.psTokens, true, error);
	if (!pixel)
		return std::nullopt;
	for (uint32_t location = 0; location < 32; ++location)
		if ((pixel->inputMask >> location & 1u) && !(vertex->outputMask >> location & 1u))
			if (!ST::zeroUnwrittenInput(pixel->spirv, location, error))
				return std::nullopt;

	uint32_t specWords[specStateBytes / 4] = {};
	const uint32_t compareOp = test.alphaTest ? static_cast<uint32_t>(test.alphaFunc) - 1u : 7u;
	specWords[1] = compareOp << alphaCompareShift;
	specWords[2] = (test.projectedMask & 0x3fu) << projectionTypeShift;
	const auto *specBytes = reinterpret_cast<const uint8_t *>(specWords);
	const std::vector<uint8_t> specState(specBytes, specBytes + specStateBytes);

	std::vector<uint8_t> sharedPixel(sharedPixelBytes, 0);
	if (test.hasBumpStage1)
	{
		const float mat0[2] = {test.bumpMatrix1[0], test.bumpMatrix1[2]};
		const float mat1[2] = {test.bumpMatrix1[1], test.bumpMatrix1[3]};
		std::memcpy(sharedPixel.data() + 48 + 16, mat0, sizeof(mat0));
		std::memcpy(sharedPixel.data() + 48 + 24, mat1, sizeof(mat1));
	}

	ST::GpuProgram program;
	program.attributes = test.attributes;
	if (decodedVs->major < 2)
	{
		std::vector<uint32_t> order;
		for (const auto &instruction : decodedVs->code)
			for (const auto &source : instruction.sources)
				if (source.type == RegInput && std::find(order.begin(), order.end(), source.index) == order.end())
					order.push_back(source.index);
		for (auto &attribute : program.attributes)
		{
			const auto it = std::find(order.begin(), order.end(), attribute.location);
			if (it != order.end())
				attribute.location = static_cast<uint32_t>(it - order.begin());
		}
	}
	program.stream = ST::VertexStream{test.vertexBytes, test.vertexStride};
	program.buffers.push_back({true, false, ST::dxsoConstantSlot(false), 1, 0,
		dxsoConstantBuffer(*decodedVs, test.vsConstants, 256)});
	program.buffers.push_back({true, false, clipPlaneBinding, 2, 0, std::vector<uint8_t>(clipPlaneBytes, 0)});
	program.buffers.push_back({false, true, ST::dxsoConstantSlot(true), 0, 0,
		dxsoConstantBuffer(*decodedPs, test.psConstants, 224)});
	program.buffers.push_back({false, true, sharedPixelBinding, 0, 1, std::move(sharedPixel)});
	program.buffers.push_back({true, true, specStateBinding, 3, 2, specState});
	program.push.assign(pushBytes, 0);
	std::memcpy(program.push.data() + pushAlphaRefOffset, &test.alphaRef, 4);
	program.pushMetalVertexIndex = 4;
	program.pushMetalPixelIndex = 3;

	if (!metal)
	{
		program.vertexEntry = program.pixelEntry = "main";
		program.vertexSpirv = std::move(vertex->spirv);
		program.pixelSpirv = std::move(pixel->spirv);
		for (const auto &sampler : test.samplers)
			program.textureBindings.emplace_back(sampler.slot, ST::dxsoImageSlot(true, sampler.slot));
		return program;
	}

	MslOptions vertexOptions, pixelOptions;
	pixelOptions.pixel = true;
	for (const auto &buffer : program.buffers)
	{
		if (buffer.vertex)
			vertexOptions.resources.push_back({0, buffer.binding, buffer.metalVertexIndex, false});
		if (buffer.pixel)
			pixelOptions.resources.push_back({0, buffer.binding, buffer.metalPixelIndex, false});
	}
	vertexOptions.resources.push_back({0, 0, program.pushMetalVertexIndex, true});
	pixelOptions.resources.push_back({0, 0, program.pushMetalPixelIndex, true});
	for (uint32_t slot = 0; slot < 16; ++slot)
		pixelOptions.resources.push_back({0, ST::dxsoImageSlot(true, slot), slot, false});
	const auto vertexMsl = mslFromSpirv(vertex->spirv, vertexOptions, error);
	if (!vertexMsl)
		return std::nullopt;
	const auto pixelMsl = mslFromSpirv(pixel->spirv, pixelOptions, error);
	if (!pixelMsl)
		return std::nullopt;
	program.vertexEntry = vertexMsl->entry;
	program.pixelEntry = pixelMsl->entry;
	program.vertexMsl = vertexMsl->text;
	program.pixelMsl = pixelMsl->text;
	return program;
}

bool runCase(const TrialCase &test, const std::filesystem::path &folder)
{
	ST::Capture adapter;
	adapter.indices = {0, 1, 2, 0, 2, 3};
	adapter.samplers = test.samplers;
	adapter.label = test.name;
	adapter.viewportWidth = targetWidth;
	adapter.viewportHeight = targetHeight;
	const ST::ConstantBlock unused{};
	const std::vector<uint8_t> everyPixel(targetWidth * targetHeight, 1);

	std::string error;
	const auto ownVkProg = buildOwnProgram(test, false, folder, error);
	if (!ownVkProg)
	{
		std::printf("%s: own-vulkan build FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto ownMtlProg = buildOwnProgram(test, true, folder, error);
	if (!ownMtlProg)
	{
		std::printf("%s: own-metal build FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto dxsoVkProg = buildDxsoProgram(test, false, error);
	if (!dxsoVkProg)
	{
		std::printf("%s: dxso-vulkan build FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto dxsoMtlProg = buildDxsoProgram(test, true, error);
	if (!dxsoMtlProg)
	{
		std::printf("%s: dxso-metal build FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}

	const auto ownVk = ST::renderVulkan(adapter, *ownVkProg, unused, unused, targetWidth, targetHeight, error);
	if (!ownVk)
	{
		std::printf("%s: own-vulkan render FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto ownMtl = ST::renderMetal(adapter, *ownMtlProg, unused, unused, targetWidth, targetHeight, error);
	if (!ownMtl)
	{
		std::printf("%s: own-metal render FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto dxsoVk = ST::renderVulkan(adapter, *dxsoVkProg, unused, unused, targetWidth, targetHeight, error);
	if (!dxsoVk)
	{
		std::printf("%s: dxso-vulkan render FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}
	const auto dxsoMtl = ST::renderMetal(adapter, *dxsoMtlProg, unused, unused, targetWidth, targetHeight, error);
	if (!dxsoMtl)
	{
		std::printf("%s: dxso-metal render FAILED: %s\n", test.name.c_str(), error.c_str());
		return false;
	}

	size_t nonZero = 0;
	for (size_t i = 0; i < ownVk->rgba.size(); i += 4)
		if (ownVk->rgba[i] != 0.0f || ownVk->rgba[i + 1] != 0.0f || ownVk->rgba[i + 2] != 0.0f || ownVk->rgba[i + 3] != 0.0f)
			++nonZero;
	const size_t total = targetWidth * targetHeight;
	std::printf("%s: nonZero=%zu/%zu\n", test.name.c_str(), nonZero, total);
	if (nonZero == 0 || (test.alphaTest && nonZero == total))
	{
		std::printf("%s: degenerate frame (nonZero=%zu/%zu)\n", test.name.c_str(), nonZero, total);
		return false;
	}
	const double vkDiff = ST::printComparison(test.name + " own-vulkan vs dxso-vulkan", *ownVk, *dxsoVk, everyPixel);
	const double mtlDiff = ST::printComparison(test.name + " own-metal vs dxso-metal", *ownMtl, *dxsoMtl, everyPixel);
	const double crossDiff = ST::printComparison(test.name + " own-vulkan vs own-metal", *ownVk, *ownMtl, everyPixel);
	return vkDiff <= maxTolerance && mtlDiff <= maxTolerance && crossDiff <= maxTolerance;
}

TrialCase quadCase(const std::string &name, std::span<const uint32_t> psTokens, bool projectedStage0 = false)
{
	TrialCase test;
	test.name = name;
	test.vsTokens = quadVertexShader();
	test.psTokens.assign(psTokens.begin(), psTokens.end());
	test.vertexBytes = quadStreamBytes(projectedStage0);
	test.vertexStride = sizeof(QuadVertex);
	test.attributes = quadAttributes();
	if (projectedStage0)
		test.projectedMask = 1u;
	return test;
}

std::optional<std::vector<uint32_t>> findArchiveShader(const std::vector<std::string> &sources, const std::string &target)
{
	std::string dumpedName = target;
	std::replace(dumpedName.begin(), dumpedName.end(), '\\', '_');
	for (const auto &path : sources)
	{
		const std::filesystem::path candidate(path);
		if (std::filesystem::is_directory(candidate))
		{
			const auto file = candidate / dumpedName;
			if (!std::filesystem::is_regular_file(file))
				continue;
			std::ifstream stream(file, std::ios::binary);
			const std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(stream), {});
			if (!bytes.empty())
				return tokensFromBytes(bytes);
			continue;
		}
		std::string error;
		const auto archive = ST::BigArchive::open(path, error);
		if (!archive)
			continue;
		for (const auto &member : archive->members())
		{
			std::string lower = member.name;
			for (auto &ch : lower)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			if (lower == target)
			{
				const auto bytes = archive->read(member.name);
				if (bytes)
					return tokensFromBytes(*bytes);
			}
		}
	}
	return std::nullopt;
}

}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <output folder> [archive.big ...]\n", argv[0]);
		return 2;
	}
	const std::filesystem::path folder = argv[1];
	std::filesystem::create_directories(folder);

	std::vector<TrialCase> cases;

	{
		auto test = quadCase("TerrainShadowDepth", terrainShadowDepthTokens);
		test.psConstants.c[0][0] = 1.0f;
		test.psConstants.c[0][1] = 255.0f / 256.0f;
		test.psConstants.c[0][2] = -1.0f / 255.0f;
		test.psConstants.c[0][3] = 0.0f;
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("TerrainShadowCutoutDepth", terrainShadowCutoutDepthTokens);
		test.psConstants.c[0][0] = 1.0f;
		test.psConstants.c[0][1] = 255.0f / 256.0f;
		test.psConstants.c[0][2] = -1.0f / 255.0f;
		test.psConstants.c[0][3] = 0.0f;
		test.samplers.push_back(makeSampler(1, 1));
		test.alphaTest = true;
		test.alphaFunc = CompareFunction::Greater;
		test.alphaRef = 96;
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("TerrainShadowReceive", terrainShadowReceiveTokens);
		test.psConstants.c[0][0] = 1.0f / 255.0f;
		test.psConstants.c[0][1] = 0.01f;
		test.psConstants.c[0][2] = 1.0f;
		test.psConstants.c[0][3] = 0.0f;
		test.psConstants.c[1][0] = -0.55f;
		test.psConstants.c[1][1] = -0.50f;
		test.psConstants.c[1][2] = -0.45f;
		test.psConstants.c[1][3] = 1.0f;
		test.psConstants.c[2][0] = 1024.0f;
		for (uint32_t slot = 0; slot < 4; ++slot)
			test.samplers.push_back(makeSampler(slot, slot + 2));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("BloomExtract", bloomExtractTokens);
		test.samplers.push_back(makeSampler(0, 7));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("BloomBlur4Tap", bloomBlur4TapTokens);
		for (uint32_t slot = 0; slot < 4; ++slot)
			test.samplers.push_back(makeSampler(slot, slot + 10));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("BloomCompositeHDR", bloomCompositeHdrTokens);
		test.samplers.push_back(makeSampler(0, 20));
		test.samplers.push_back(makeSampler(1, 21));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("PostCopy", postCopyTokens);
		test.samplers.push_back(makeSampler(0, 22));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("BloomComposite", bloomCompositeTokens);
		test.samplers.push_back(makeSampler(0, 23));
		test.samplers.push_back(makeSampler(1, 24));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("ToneMapOnly", toneMapOnlyTokens);
		test.samplers.push_back(makeSampler(0, 25));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("PostFXAA", postFxaaTokens);
		for (uint32_t slot = 0; slot < 4; ++slot)
			test.samplers.push_back(makeSampler(slot, slot + 26));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("GlowBlur4Tap", glowBlur4TapTokens);
		const float weights[4] = {0.15f, 0.35f, 0.35f, 0.15f};
		for (uint32_t slot = 0; slot < 4; ++slot)
		{
			for (unsigned c = 0; c < 4; ++c)
				test.psConstants.c[slot][c] = weights[slot];
			test.samplers.push_back(makeSampler(slot, slot + 32));
		}
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("ColorLookupAtlas", colorLookupAtlasTokens);
		constexpr float lutSize = 32.0f;
		constexpr float sliceWidth = 34.0f;
		constexpr float atlasWidth = 34.0f * 34.0f;
		test.psConstants.c[0][0] = 1.0f;
		test.psConstants.c[0][1] = -0.5f / lutSize;
		test.psConstants.c[0][2] = 0.0f;
		test.psConstants.c[0][3] = 1.0f;
		test.psConstants.c[1][0] = lutSize / atlasWidth;
		test.psConstants.c[1][1] = (sliceWidth + 1.0f) / atlasWidth;
		test.psConstants.c[2][0] = sliceWidth / atlasWidth;
		test.psConstants.c[2][3] = 0.75f;
		test.samplers.push_back(makeSampler(0, 60));
		test.samplers.push_back(makeSampler(1, 61));
		test.samplers.push_back(makeSampler(2, 61));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("WaterReflectionProjected", waterReflectionTokens, true);
		test.psConstants.c[0][0] = 0.25f;
		test.psConstants.c[0][1] = 0.25f;
		test.psConstants.c[0][2] = 0.25f;
		test.psConstants.c[0][3] = 0.60f;
		test.samplers.push_back(makeSampler(0, 30));
		cases.push_back(std::move(test));
	}
	{
		auto test = quadCase("WaterReflectionUnprojected", waterReflectionTokens, false);
		test.psConstants.c[0][0] = 0.30f;
		test.psConstants.c[0][1] = 0.35f;
		test.psConstants.c[0][2] = 0.40f;
		test.psConstants.c[0][3] = 0.70f;
		test.samplers.push_back(makeSampler(0, 31));
		cases.push_back(std::move(test));
	}

	std::vector<std::string> archivePaths;
	for (int i = 2; i < argc; ++i)
		archivePaths.emplace_back(argv[i]);

	if (!archivePaths.empty())
	{
		const auto monochrome = findArchiveShader(archivePaths, "shaders\\monochrome.pso");
		const auto wavePs = findArchiveShader(archivePaths, "shaders\\wave.pso");
		const auto waveVs = findArchiveShader(archivePaths, "shaders\\wave.vso");
		if (!monochrome || !wavePs || !waveVs)
		{
			std::fprintf(stderr, "missing archive shader(s): monochrome=%d wave.pso=%d wave.vso=%d\n",
				monochrome.has_value(), wavePs.has_value(), waveVs.has_value());
			return 1;
		}
		{
			auto test = quadCase("GameMonochrome", *monochrome);
			test.psConstants.c[0][0] = 0.30f;
			test.psConstants.c[0][1] = 0.59f;
			test.psConstants.c[0][2] = 0.11f;
			test.psConstants.c[0][3] = 1.0f;
			test.psConstants.c[1][0] = 0.90f;
			test.psConstants.c[1][1] = 0.45f;
			test.psConstants.c[1][2] = 0.75f;
			test.psConstants.c[1][3] = 1.0f;
			test.psConstants.c[2][0] = 0.65f;
			test.psConstants.c[2][1] = 0.65f;
			test.psConstants.c[2][2] = 0.65f;
			test.psConstants.c[2][3] = 1.0f;
			test.samplers.push_back(makeSampler(0, 40));
			cases.push_back(std::move(test));
		}
		{
			TrialCase test;
			test.name = "GameWavePair";
			test.vsTokens = *waveVs;
			test.psTokens = *wavePs;
			test.checkVsHandWritten = true;
			test.vertexBytes = waveStreamBytes();
			test.vertexStride = sizeof(WaveVertex);
			test.attributes = waveAttributes();
			test.vsConstants.c[2][0] = 1.0f;
			test.vsConstants.c[3][1] = 1.0f;
			test.vsConstants.c[4][2] = 0.5f;
			test.vsConstants.c[4][3] = 0.25f;
			test.vsConstants.c[5][3] = 1.0f;
			test.vsConstants.c[6][0] = 0.5f;
			test.vsConstants.c[6][1] = -0.5f;
			test.vsConstants.c[6][2] = 0.5f;
			test.vsConstants.c[6][3] = 0.5f;
			test.hasBumpStage1 = true;
			test.bumpMatrix1 = {0.08f, 0.02f, -0.03f, 0.06f};
			test.samplers.push_back(makeSampler(0, 50, false));
			test.samplers.push_back(makeSampler(1, 51, true));
			cases.push_back(std::move(test));
		}
	}

	unsigned passed = 0;
	for (const auto &test : cases)
	{
		if (runCase(test, folder))
			++passed;
	}
	std::printf("handwritten trial: %u of %zu cases passed\n", passed, cases.size());
	return passed == cases.size() ? 0 : 1;
}
