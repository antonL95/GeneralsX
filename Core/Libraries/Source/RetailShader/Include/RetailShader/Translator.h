#pragma once

#include "RetailShader/Bytecode.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

constexpr unsigned floatConstantCount = 256;
constexpr unsigned pixelFloatConstantCount = 224;
constexpr unsigned intConstantCount = 16;
constexpr unsigned boolConstantCount = 16;
constexpr unsigned textureSlotCount = 16;
constexpr unsigned vertexTextureSlotCount = 4;
constexpr unsigned bumpStageCount = 8;

constexpr unsigned varyingTexcoord = 0;
constexpr unsigned varyingColor = 8;
constexpr unsigned varyingFog = 10;
constexpr unsigned varyingOther = 11;
constexpr unsigned varyingLocationCount = 32;

constexpr unsigned mslVertexConstantBuffer = 1;
constexpr unsigned mslPixelConstantBuffer = 0;
constexpr unsigned glslVertexConstantBinding = 0;
constexpr unsigned glslPixelConstantBinding = 1;
constexpr unsigned glslPixelTextureBinding = 2;
constexpr unsigned glslVertexTextureBinding = glslPixelTextureBinding + textureSlotCount;

enum class CompareFunction : int32_t
{
	Never = 1,
	Less = 2,
	Equal = 3,
	LessEqual = 4,
	Greater = 5,
	NotEqual = 6,
	GreaterEqual = 7,
	Always = 8
};

enum class FogMode : int32_t
{
	Off = 0,
	Vertex = 1,
	Exp = 2,
	Exp2 = 3,
	Linear = 4
};

struct FixedState
{
	float alphaTest[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	float fogColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	float fog[4] = {0.0f, 0.0f, 1.0f, 0.0f};
	float bumpMatrix[bumpStageCount][4] = {};
	float bumpLuminance[bumpStageCount][4] = {};
};

constexpr uint32_t uniformRegisterBytes = 16;
constexpr uint32_t uniformBoolBytes = 16;
constexpr uint32_t uniformFixedBytes = sizeof(FixedState);
static_assert(uniformFixedBytes == 304);
constexpr uint32_t clipPlaneSlots = 6;
constexpr uint32_t uniformClipBytes = clipPlaneSlots * uniformRegisterBytes;

struct UniformLayout
{
	uint32_t floatRegisters = 0;
	uint32_t intRegisters = 0;
	uint32_t boolRegisters = 0;

	constexpr uint32_t intOffset() const { return floatRegisters * uniformRegisterBytes; }
	constexpr uint32_t boolOffset() const { return intOffset() + intRegisters * uniformRegisterBytes; }
	constexpr uint32_t fixedOffset() const { return boolOffset() + uniformBoolBytes; }
	constexpr uint32_t bytes() const { return fixedOffset() + uniformFixedBytes; }
};

struct Constants
{
	float c[floatConstantCount][4] = {};
	int32_t i[intConstantCount][4] = {};
	uint32_t boolMask = 0;
	FixedState fixed;

	void setBool(unsigned index, bool value)
	{
		boolMask = value ? boolMask | 1u << index : boolMask & ~(1u << index);
	}
	void setAlphaTest(bool enabled, CompareFunction function, unsigned reference)
	{
		fixed.alphaTest[0] = enabled ? 1.0f : 0.0f;
		fixed.alphaTest[1] = static_cast<float>(reference);
		fixed.alphaTest[2] = static_cast<float>(static_cast<int32_t>(function));
	}
	std::vector<uint8_t> pack(const UniformLayout &layout) const;
};

enum class SpirvWriter : uint8_t
{
	Glslang,
	Own
};

struct Options
{
	std::array<TextureKind, textureSlotCount> textureKinds{};
	uint32_t projectedTextures = 0;
	bool clipPlanes = false;
	SpirvWriter spirvWriter = SpirvWriter::Own;
};

struct VertexInput
{
	uint32_t location;
	uint32_t usage;
	uint32_t usageIndex;
	bool declared;
};

struct Varying
{
	uint32_t location;
	uint32_t usage;
	uint32_t usageIndex;
};

struct TextureUse
{
	uint32_t slot;
	TextureKind kind;
	bool vertexStage;
};

struct Interface
{
	bool pixel = false;
	uint32_t major = 0;
	uint32_t minor = 0;
	std::vector<VertexInput> inputs;
	std::vector<Varying> varyings;
	std::vector<TextureUse> textures;
	uint32_t floatConstantsUsed = 0;
	uint32_t intConstantsUsed = 0;
	uint32_t boolConstantsUsed = 0;
	bool relativeConstants = false;
	bool writesDepth = false;
	bool discards = false;
	bool usesBumpMatrices = false;
};

uint32_t textureSlotMask(const Interface &shaderInterface);

struct Translation
{
	std::string text;
	std::vector<uint32_t> spirv;
	std::string entry;
	Interface shaderInterface;
};

uint32_t varyingLocation(uint32_t usage, uint32_t index);
UniformLayout uniformLayout(const Interface &shaderInterface);
std::optional<Translation> translate(const Shader &shader, const Options &options, std::string &error);
std::optional<Translation> translate(std::span<const uint32_t> tokens, const Options &options, std::string &error);

}
