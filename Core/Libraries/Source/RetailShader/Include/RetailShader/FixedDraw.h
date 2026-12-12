#pragma once

#include "RetailShader/FixedFunction.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RetailShader
{

constexpr unsigned fixedRenderStateCount = 256;
constexpr unsigned fixedStageStateCount = 33;

namespace DeclType
{
constexpr uint32_t Float1 = 0;
constexpr uint32_t Float2 = 1;
constexpr uint32_t Float3 = 2;
constexpr uint32_t Float4 = 3;
constexpr uint32_t Color = 4;
}

struct FixedVertexElement
{
	uint32_t usage = 0;
	uint32_t index = 0;
	uint32_t type = 0;
	uint32_t offset = 0;
};

struct FixedLightState
{
	uint32_t type = 0;
	float diffuse[4] = {};
	float specular[4] = {};
	float ambient[4] = {};
	float position[3] = {};
	float direction[3] = {};
	float range = 0.0f;
	float falloff = 0.0f;
	float attenuation[3] = {};
	float theta = 0.0f;
	float phi = 0.0f;
};

struct FixedDrawState
{
	std::array<uint32_t, fixedRenderStateCount> render{};
	std::array<std::array<uint32_t, fixedStageStateCount>, fixedStageCount> stage{};
	std::vector<FixedVertexElement> elements;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	float texture[fixedStageCount][4][4] = {};
	float material[4][4] = {};
	float materialPower = 0.0f;
	std::vector<FixedLightState> lights;
	float viewport[4] = {0.0f, 0.0f, 1.0f, 1.0f};
	bool points = false;
	std::array<TextureKind, fixedStageCount> textures{};
	std::uint32_t unboundTextures = 0;
};

std::optional<std::vector<FixedVertexElement>> fvfElements(uint32_t fvf, uint32_t &stride, std::string &error);
uint32_t declTypeSize(uint32_t type);
uint32_t activeFixedStages(const FixedDrawState &state);
std::optional<FixedVertexKey> fixedVertexKey(const FixedDrawState &state, bool pixelFixed, std::string &error);
std::optional<FixedPixelKey> fixedPixelKey(const FixedDrawState &state, std::string &error);
std::bitset<floatConstantCount> fixedInstanceRegisters(const FixedDrawState &state);
void fixedVertexConstants(const FixedDrawState &state, Constants &constants);
void fixedVertexMemberConstants(const FixedDrawState &state, Constants &constants);
void fixedPixelConstants(const FixedDrawState &state, Constants &constants);

}
