#include "FixedSynthetic.h"

namespace ShaderTrial
{
namespace
{

constexpr uint32_t fvfScreenPosition = 0x004;
constexpr uint32_t fvfOneTexCoord = 0x100;
constexpr uint32_t usageScreenPosition = 9;

constexpr uint32_t zEnable = 7, fillMode = 8, zWriteEnable = 14, alphaTestEnable = 15, cullMode = 22;
constexpr uint32_t alphaBlendEnable = 27, fogEnable = 28, stencilEnable = 52, lighting = 137, colorVertex = 141;
constexpr uint32_t diffuseSource = 145, specularSource = 146, colorWriteEnable = 168;

constexpr uint32_t colorOp = 1, colorArg1 = 2, colorArg2 = 3, alphaOp = 4, alphaArg1 = 5, alphaArg2 = 6;
constexpr uint32_t texCoordIndex = 11, addressU = 13, addressV = 14, magFilter = 16, minFilter = 17;
constexpr uint32_t transformFlags = 24, colorArg0 = 26, alphaArg0 = 27, resultArg = 28;

constexpr uint32_t opDisable = 1, opSelectArg1 = 2, opModulate = 4;
constexpr uint32_t argDiffuse = 0, argCurrent = 1, argTexture = 2;
constexpr uint32_t addressClamp = 3, filterLinear = 2, cullNone = 1, cullCounterClockwise = 3, fillSolid = 3;

void identity(float (&matrix)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
			matrix[row][column] = row == column ? 1.0f : 0.0f;
}

RetailShader::FixedDrawState defaultState(uint32_t fvf)
{
	RetailShader::FixedDrawState state;
	uint32_t stride = 0;
	std::string error;
	state.elements = *RetailShader::fvfElements(fvf, stride, error);
	identity(state.world);
	identity(state.view);
	identity(state.projection);
	identity(state.material);
	for (auto &matrix : state.texture)
		identity(matrix);
	for (uint32_t stage = 0; stage < RetailShader::fixedStageCount; ++stage)
	{
		auto &tss = state.stage[stage];
		tss[colorOp] = stage == 0 ? opModulate : opDisable;
		tss[colorArg1] = argTexture;
		tss[colorArg2] = argCurrent;
		tss[alphaOp] = stage == 0 ? opSelectArg1 : opDisable;
		tss[alphaArg1] = argTexture;
		tss[alphaArg2] = argCurrent;
		tss[texCoordIndex] = stage;
		tss[colorArg0] = argCurrent;
		tss[alphaArg0] = argCurrent;
		tss[resultArg] = argCurrent;
	}
	state.render[zEnable] = 1;
	state.render[zWriteEnable] = 1;
	state.render[fillMode] = fillSolid;
	state.render[cullMode] = cullCounterClockwise;
	state.render[lighting] = 1;
	state.render[colorVertex] = 1;
	state.render[diffuseSource] = 1;
	state.render[specularSource] = 2;
	state.render[colorWriteEnable] = 15;
	return state;
}

RetailShader::FixedDrawState waterReflectionCopy()
{
	auto state = defaultState(fvfScreenPosition | fvfOneTexCoord);
	state.render[zEnable] = 0;
	state.render[zWriteEnable] = 0;
	state.render[stencilEnable] = 0;
	state.render[cullMode] = cullNone;
	state.render[lighting] = 0;
	state.render[fogEnable] = 0;
	state.render[alphaTestEnable] = 0;
	state.render[alphaBlendEnable] = 0;
	auto &first = state.stage[0];
	first[texCoordIndex] = 0;
	first[transformFlags] = 0;
	first[colorOp] = opSelectArg1;
	first[colorArg1] = argTexture;
	first[colorArg2] = argDiffuse;
	first[alphaOp] = opSelectArg1;
	first[alphaArg1] = argTexture;
	first[alphaArg2] = argDiffuse;
	first[addressU] = addressClamp;
	first[addressV] = addressClamp;
	first[minFilter] = filterLinear;
	first[magFilter] = filterLinear;
	state.stage[1][colorOp] = opDisable;
	state.viewport[2] = 1024.0f;
	state.viewport[3] = 768.0f;
	return state;
}

}

std::vector<SyntheticFixedDraw> syntheticFixedDraws()
{
	return {{"synthetic:water-reflection-copy", waterReflectionCopy()}};
}

std::optional<RetailShader::FixedDrawState> withoutLeftoverTransforms(const RetailShader::FixedDrawState &state)
{
	if (state.elements.empty() || state.elements.front().usage != usageScreenPosition)
		return std::nullopt;
	auto plain = state;
	bool changed = false;
	for (uint32_t stage = 0; stage < RetailShader::fixedStageCount; ++stage)
	{
		auto &tss = plain.stage[stage];
		changed |= tss[texCoordIndex] != stage || tss[transformFlags] != 0;
		tss[texCoordIndex] = stage;
		tss[transformFlags] = 0;
	}
	if (!changed)
		return std::nullopt;
	return plain;
}

}
