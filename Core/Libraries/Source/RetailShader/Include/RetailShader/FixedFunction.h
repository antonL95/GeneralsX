#pragma once

#include "RetailShader/Translator.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace RetailShader
{

constexpr unsigned fixedStageCount = 8;
constexpr unsigned fixedLightCount = 4;
constexpr unsigned fixedTexcoordSetCount = 8;

namespace FixedRegister
{
constexpr uint32_t worldView = 0;
constexpr uint32_t projection = 4;
constexpr uint32_t normalMatrix = 8;
constexpr uint32_t viewport = 11;
constexpr uint32_t materialDiffuse = 12;
constexpr uint32_t materialAmbient = 13;
constexpr uint32_t materialSpecular = 14;
constexpr uint32_t materialEmissive = 15;
constexpr uint32_t materialPower = 16;
constexpr uint32_t globalAmbient = 17;
constexpr uint32_t pointSize = 18;
constexpr uint32_t pointScale = 19;
constexpr uint32_t textureMatrix = 20;
constexpr uint32_t light = textureMatrix + 4 * fixedStageCount;
constexpr uint32_t lightRegisters = 7;
constexpr uint32_t vertexCount = light + lightRegisters * fixedLightCount;
constexpr uint32_t textureFactor = 0;
constexpr uint32_t pixelCount = 1;
}

namespace FixedLight
{
constexpr uint32_t position = 0;
constexpr uint32_t direction = 1;
constexpr uint32_t diffuse = 2;
constexpr uint32_t specular = 3;
constexpr uint32_t ambient = 4;
constexpr uint32_t attenuation = 5;
constexpr uint32_t spot = 6;
}

enum class PositionKind : uint8_t
{
	Object,
	Screen
};

enum class LightKind : uint8_t
{
	None,
	Point,
	Spot,
	Directional
};

enum class MaterialSource : uint8_t
{
	Material,
	Color1,
	Color2
};

enum class TexcoordSource : uint8_t
{
	Vertex,
	CameraNormal,
	CameraPosition,
	CameraReflection,
	SphereMap
};

struct FixedVertexStage
{
	TexcoordSource source = TexcoordSource::Vertex;
	uint8_t index = 0;
	uint8_t transformCount = 0;
	bool projected = false;

	auto operator<=>(const FixedVertexStage &) const = default;
};

struct FixedVertexKey
{
	PositionKind position = PositionKind::Object;
	bool normal = false;
	bool diffuse = false;
	bool specular = false;
	std::array<uint8_t, fixedTexcoordSetCount> texcoordSizes{};
	bool lighting = false;
	std::array<LightKind, fixedLightCount> lights{};
	bool localViewer = false;
	bool normalizeNormals = false;
	bool specularEnable = false;
	bool colorVertex = true;
	MaterialSource diffuseSource = MaterialSource::Color1;
	MaterialSource ambientSource = MaterialSource::Material;
	MaterialSource specularSource = MaterialSource::Color2;
	MaterialSource emissiveSource = MaterialSource::Material;
	std::array<FixedVertexStage, fixedStageCount> stages{};
	bool rangeFog = false;
	bool pointSize = false;
	bool pointScale = false;
	bool clipPlanes = false;

	auto operator<=>(const FixedVertexKey &) const = default;
};

enum class StageOperation : uint8_t
{
	Disable = 1,
	SelectArg1,
	SelectArg2,
	Modulate,
	Modulate2x,
	Modulate4x,
	Add,
	AddSigned,
	AddSigned2x,
	Subtract,
	AddSmooth,
	BlendDiffuseAlpha,
	BlendTextureAlpha,
	BlendFactorAlpha,
	BlendTextureAlphaPremultiplied,
	BlendCurrentAlpha,
	Premodulate,
	ModulateAlphaAddColor,
	ModulateColorAddAlpha,
	ModulateInverseAlphaAddColor,
	ModulateInverseColorAddAlpha,
	BumpEnvMap,
	BumpEnvMapLuminance,
	DotProduct3,
	MultiplyAdd,
	Lerp
};

namespace StageArgument
{
constexpr uint8_t Diffuse = 0;
constexpr uint8_t Current = 1;
constexpr uint8_t Texture = 2;
constexpr uint8_t Factor = 3;
constexpr uint8_t Specular = 4;
constexpr uint8_t Temp = 5;
constexpr uint8_t SelectMask = 0x0f;
constexpr uint8_t Complement = 0x10;
constexpr uint8_t AlphaReplicate = 0x20;
}

struct FixedPixelStage
{
	StageOperation colorOperation = StageOperation::Disable;
	std::array<uint8_t, 3> colorArguments{StageArgument::Current, StageArgument::Texture, StageArgument::Current};
	StageOperation alphaOperation = StageOperation::Disable;
	std::array<uint8_t, 3> alphaArguments{StageArgument::Current, StageArgument::Texture, StageArgument::Current};
	bool resultTemp = false;
	TextureKind texture = TextureKind::Texture2D;
	bool textureBound = true;
	bool projected = false;

	auto operator<=>(const FixedPixelStage &) const = default;
};

struct FixedPixelKey
{
	std::array<FixedPixelStage, fixedStageCount> stages{};
	bool specularAdd = false;
	bool pointSprite = false;

	auto operator<=>(const FixedPixelKey &) const = default;
};

uint64_t fixedKeyHash(const FixedVertexKey &key);
uint64_t fixedKeyHash(const FixedPixelKey &key);
std::optional<Translation> fixedVertexShader(const FixedVertexKey &key, std::string &error, const Options &options = {});
std::optional<Translation> fixedPixelShader(const FixedPixelKey &key, std::string &error, const Options &options = {});
void setTransposed(Constants &constants, uint32_t first, const float (&matrix)[4][4]);

}
