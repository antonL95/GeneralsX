#include "RetailShader/FixedDraw.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace RetailShader
{
namespace
{

namespace Render
{
constexpr uint32_t alphaTestEnable = 15;
constexpr uint32_t alphaReference = 24;
constexpr uint32_t alphaFunction = 25;
constexpr uint32_t fogEnable = 28;
constexpr uint32_t specularEnable = 29;
constexpr uint32_t fogColor = 34;
constexpr uint32_t fogTableMode = 35;
constexpr uint32_t fogStart = 36;
constexpr uint32_t fogEnd = 37;
constexpr uint32_t fogDensity = 38;
constexpr uint32_t rangeFogEnable = 48;
constexpr uint32_t textureFactor = 60;
constexpr uint32_t clipping = 136;
constexpr uint32_t lighting = 137;
constexpr uint32_t clipPlaneEnable = 152;
constexpr uint32_t ambient = 139;
constexpr uint32_t fogVertexMode = 140;
constexpr uint32_t colorVertex = 141;
constexpr uint32_t localViewer = 142;
constexpr uint32_t normalizeNormals = 143;
constexpr uint32_t diffuseSource = 145;
constexpr uint32_t specularSource = 146;
constexpr uint32_t ambientSource = 147;
constexpr uint32_t emissiveSource = 148;
constexpr uint32_t pointSize = 154;
constexpr uint32_t pointSizeMin = 155;
constexpr uint32_t pointSpriteEnable = 156;
constexpr uint32_t pointScaleEnable = 157;
constexpr uint32_t pointScaleA = 158;
constexpr uint32_t pointScaleB = 159;
constexpr uint32_t pointScaleC = 160;
constexpr uint32_t pointSizeMax = 166;
}

namespace Stage
{
constexpr uint32_t colorOperation = 1;
constexpr uint32_t colorArgument1 = 2;
constexpr uint32_t colorArgument2 = 3;
constexpr uint32_t alphaOperation = 4;
constexpr uint32_t alphaArgument1 = 5;
constexpr uint32_t alphaArgument2 = 6;
constexpr uint32_t bumpMatrix00 = 7;
constexpr uint32_t texcoordIndex = 11;
constexpr uint32_t bumpScale = 22;
constexpr uint32_t bumpOffset = 23;
constexpr uint32_t transformFlags = 24;
constexpr uint32_t colorArgument0 = 26;
constexpr uint32_t alphaArgument0 = 27;
constexpr uint32_t result = 28;
constexpr uint32_t projectedFlag = 0x100;
constexpr uint32_t resultTemp = 5;
}

constexpr uint32_t usagePositionT = 9;
constexpr uint32_t lightTypeLimit = 3;

float bits(uint32_t value)
{
	return std::bit_cast<float>(value);
}

void color(uint32_t value, float (&out)[4])
{
	out[0] = float((value >> 16) & 0xff) / 255.0f;
	out[1] = float((value >> 8) & 0xff) / 255.0f;
	out[2] = float(value & 0xff) / 255.0f;
	out[3] = float(value >> 24) / 255.0f;
}

void multiply(const float (&a)[4][4], const float (&b)[4][4], float (&out)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
		{
			float sum = 0.0f;
			for (unsigned k = 0; k < 4; ++k)
				sum += a[row][k] * b[k][column];
			out[row][column] = sum;
		}
}

bool inverse3(const float (&m)[4][4], float (&out)[3][3])
{
	const float c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
	const float c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2];
	const float c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
	const float determinant = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
	if (determinant == 0.0f)
		return false;
	const float scale = 1.0f / determinant;
	out[0][0] = c00 * scale;
	out[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * scale;
	out[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * scale;
	out[1][0] = c01 * scale;
	out[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * scale;
	out[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * scale;
	out[2][0] = c02 * scale;
	out[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * scale;
	out[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * scale;
	return true;
}

void setRegister(Constants &constants, uint32_t index, float x, float y, float z, float w)
{
	constants.c[index][0] = x;
	constants.c[index][1] = y;
	constants.c[index][2] = z;
	constants.c[index][3] = w;
}

void setRegister(Constants &constants, uint32_t index, const float (&value)[4])
{
	setRegister(constants, index, value[0], value[1], value[2], value[3]);
}

const FixedVertexElement *findElement(const FixedDrawState &state, uint32_t usage, uint32_t index)
{
	for (const auto &element : state.elements)
		if (element.usage == usage && element.index == index)
			return &element;
	return nullptr;
}

MaterialSource materialSource(uint32_t value)
{
	return value <= 2 ? static_cast<MaterialSource>(value) : MaterialSource::Material;
}

void setFog(const FixedDrawState &state, Constants &constants, float mode)
{
	color(state.render[Render::fogColor], constants.fixed.fogColor);
	constants.fixed.fog[0] = mode;
	constants.fixed.fog[1] = bits(state.render[Render::fogStart]);
	constants.fixed.fog[2] = bits(state.render[Render::fogEnd]);
	constants.fixed.fog[3] = bits(state.render[Render::fogDensity]);
}

bool tableFog(const FixedDrawState &state)
{
	return state.render[Render::fogEnable] && state.render[Render::fogTableMode];
}

}

uint32_t declTypeSize(uint32_t type)
{
	switch (type)
	{
		case DeclType::Float1: return 4;
		case DeclType::Float2: return 8;
		case DeclType::Float3: return 12;
		case DeclType::Float4: return 16;
		case DeclType::Color: return 4;
	}
	return 0;
}

std::optional<std::vector<FixedVertexElement>> fvfElements(uint32_t fvf, uint32_t &stride, std::string &error)
{
	constexpr uint32_t positionMask = 0x00e, xyz = 0x002, xyzrhw = 0x004, normal = 0x010, pointSize = 0x020,
		diffuse = 0x040, specular = 0x080;
	std::vector<FixedVertexElement> elements;
	uint32_t offset = 0;
	const auto add = [&](uint32_t usage, uint32_t index, uint32_t type) {
		elements.push_back({usage, index, type, offset});
		offset += declTypeSize(type);
	};
	const uint32_t position = fvf & positionMask;
	if (position == xyz)
		add(UsagePosition, 0, DeclType::Float3);
	else if (position == xyzrhw)
		add(usagePositionT, 0, DeclType::Float4);
	else
	{
		error = "vertex format position kind " + std::to_string(position) + " is not supported";
		return std::nullopt;
	}
	if (fvf & normal)
		add(UsageNormal, 0, DeclType::Float3);
	if (fvf & pointSize)
		add(UsagePointSize, 0, DeclType::Float1);
	if (fvf & diffuse)
		add(UsageColor, 0, DeclType::Color);
	if (fvf & specular)
		add(UsageColor, 1, DeclType::Color);
	const uint32_t sets = (fvf >> 8) & 0xf;
	if (sets > fixedTexcoordSetCount)
	{
		error = "vertex format has " + std::to_string(sets) + " texture coordinate sets";
		return std::nullopt;
	}
	for (uint32_t set = 0; set < sets; ++set)
	{
		static constexpr uint32_t types[4] = {DeclType::Float2, DeclType::Float3, DeclType::Float4, DeclType::Float1};
		add(UsageTexcoord, set, types[(fvf >> (16 + set * 2)) & 3]);
	}
	stride = offset;
	return elements;
}

uint32_t activeFixedStages(const FixedDrawState &state)
{
	for (uint32_t count = 0; count < fixedStageCount; ++count)
	{
		const auto &stage = state.stage[count];
		const auto op = static_cast<StageOperation>(stage[Stage::colorOperation]);
		if (stage[Stage::colorOperation] <= uint32_t(StageOperation::Disable))
			return count;
		if ((state.unboundTextures & (1u << count)) == 0)
			continue;
		const auto texture = [&](unsigned arg) {
			return (stage[arg] & StageArgument::SelectMask) == StageArgument::Texture;
		};
		const bool usesFirst = op != StageOperation::SelectArg2;
		const bool usesSecond = op != StageOperation::SelectArg1 && op != StageOperation::Premodulate;
		const bool usesThird = op == StageOperation::MultiplyAdd || op == StageOperation::Lerp;
		if ((usesFirst && texture(Stage::colorArgument1)) || (usesSecond && texture(Stage::colorArgument2)) ||
			(usesThird && texture(Stage::colorArgument0)))
			return count;
	}
	return fixedStageCount;
}

std::optional<FixedVertexKey> fixedVertexKey(const FixedDrawState &state, bool pixelFixed, std::string &error)
{
	FixedVertexKey key;
	const bool screen = findElement(state, usagePositionT, 0) != nullptr;
	if (!screen && !findElement(state, UsagePosition, 0))
	{
		error = "vertex format without a position";
		return std::nullopt;
	}
	key.position = screen ? PositionKind::Screen : PositionKind::Object;
	key.normal = findElement(state, UsageNormal, 0) != nullptr;
	key.diffuse = findElement(state, UsageColor, 0) != nullptr;
	key.specular = findElement(state, UsageColor, 1) != nullptr;
	for (uint32_t set = 0; set < fixedTexcoordSetCount; ++set)
		if (const auto *element = findElement(state, UsageTexcoord, set))
			key.texcoordSizes[set] = static_cast<uint8_t>(element->type == DeclType::Color ? 4 : declTypeSize(element->type) / 4);
	key.lighting = state.render[Render::lighting] && !screen;
	if (key.lighting)
	{
		if (state.lights.size() > fixedLightCount)
		{
			error = std::to_string(state.lights.size()) + " lights enabled";
			return std::nullopt;
		}
		for (size_t index = 0; index < state.lights.size(); ++index)
		{
			const uint32_t type = state.lights[index].type;
			if (type == 0 || type > lightTypeLimit)
			{
				error = "light type " + std::to_string(type);
				return std::nullopt;
			}
			key.lights[index] = static_cast<LightKind>(type);
		}
		key.localViewer = state.render[Render::localViewer] != 0;
		key.normalizeNormals = state.render[Render::normalizeNormals] != 0;
		key.specularEnable = state.render[Render::specularEnable] != 0;
		key.colorVertex = state.render[Render::colorVertex] != 0;
		key.diffuseSource = materialSource(state.render[Render::diffuseSource]);
		key.ambientSource = materialSource(state.render[Render::ambientSource]);
		key.specularSource = materialSource(state.render[Render::specularSource]);
		key.emissiveSource = materialSource(state.render[Render::emissiveSource]);
	}
	const uint32_t stages = pixelFixed ? activeFixedStages(state) : fixedStageCount;
	for (uint32_t stage = 0; stage < stages; ++stage)
	{
		const uint32_t index = state.stage[stage][Stage::texcoordIndex];
		const uint32_t source = index >> 16;
		const uint32_t flags = state.stage[stage][Stage::transformFlags];
		if (source > uint32_t(TexcoordSource::SphereMap))
		{
			error = "texture coordinate source " + std::to_string(source) + " on stage " + std::to_string(stage);
			return std::nullopt;
		}
		auto &out = key.stages[stage];
		out.source = static_cast<TexcoordSource>(source);
		out.index = static_cast<uint8_t>((index & 0xffff) % fixedTexcoordSetCount);
		out.transformCount = static_cast<uint8_t>(std::min<uint32_t>(flags & 0xff, 4));
		out.projected = (flags & Stage::projectedFlag) != 0;
	}
	key.rangeFog = state.render[Render::fogEnable] && !state.render[Render::fogTableMode] && state.render[Render::rangeFogEnable];
	key.pointSize = state.points;
	key.pointScale = state.points && state.render[Render::pointScaleEnable];
	key.clipPlanes = !screen && state.render[Render::clipping] && (state.render[Render::clipPlaneEnable] & ((1u << clipPlaneSlots) - 1)) != 0;
	return key;
}

std::optional<FixedPixelKey> fixedPixelKey(const FixedDrawState &state, std::string &error)
{
	FixedPixelKey key;
	const uint32_t stages = activeFixedStages(state);
	for (uint32_t stage = 0; stage < stages; ++stage)
	{
		const auto &in = state.stage[stage];
		auto &out = key.stages[stage];
		const auto operation = [&](uint32_t value) -> std::optional<StageOperation> {
			if (value < uint32_t(StageOperation::Disable) || value > uint32_t(StageOperation::Lerp))
			{
				error = "stage " + std::to_string(stage) + " operation " + std::to_string(value);
				return std::nullopt;
			}
			return static_cast<StageOperation>(value);
		};
		const auto color = operation(in[Stage::colorOperation]);
		const auto alpha = color ? operation(in[Stage::alphaOperation]) : std::nullopt;
		if (!alpha)
			return std::nullopt;
		out.colorOperation = *color;
		out.alphaOperation = *alpha;
		out.colorArguments = {uint8_t(in[Stage::colorArgument0]), uint8_t(in[Stage::colorArgument1]), uint8_t(in[Stage::colorArgument2])};
		out.alphaArguments = {uint8_t(in[Stage::alphaArgument0]), uint8_t(in[Stage::alphaArgument1]), uint8_t(in[Stage::alphaArgument2])};
		out.resultTemp = in[Stage::result] == Stage::resultTemp;
		out.texture = state.textures[stage];
		out.textureBound = (state.unboundTextures & (1u << stage)) == 0;
		out.projected = (in[Stage::transformFlags] & Stage::projectedFlag) != 0;
	}
	if (stages && stages < fixedStageCount &&
		state.stage[stages][Stage::colorOperation] > uint32_t(StageOperation::Disable))
	{
		auto &first = key.stages.front();
		if (first.resultTemp && first.alphaOperation == StageOperation::Disable)
		{
			first.alphaOperation = StageOperation::SelectArg1;
			first.alphaArguments[1] = StageArgument::Diffuse;
		}
		key.stages[stages - 1].resultTemp = false;
	}
	key.specularAdd = state.render[Render::specularEnable] != 0;
	key.pointSprite = state.points && state.render[Render::pointSpriteEnable];
	return key;
}

std::bitset<floatConstantCount> fixedInstanceRegisters(const FixedDrawState &state)
{
	std::bitset<floatConstantCount> registers;
	const auto add = [&](uint32_t first, uint32_t count) {
		for (uint32_t reg = first; reg < first + count; ++reg)
			registers.set(reg);
	};
	add(FixedRegister::worldView, 4);
	add(FixedRegister::normalMatrix, 3);
	add(FixedRegister::materialDiffuse, FixedRegister::globalAmbient - FixedRegister::materialDiffuse + 1);
	const size_t lights = std::min<size_t>(state.lights.size(), fixedLightCount);
	add(FixedRegister::light, static_cast<uint32_t>(lights) * FixedRegister::lightRegisters);
	return registers;
}

void fixedVertexMemberConstants(const FixedDrawState &state, Constants &constants)
{
	float worldView[4][4];
	multiply(state.world, state.view, worldView);
	setTransposed(constants, FixedRegister::worldView, worldView);
	float normal[3][3] = {};
	if (inverse3(worldView, normal))
		for (unsigned row = 0; row < 3; ++row)
			setRegister(constants, FixedRegister::normalMatrix + row, normal[row][0], normal[row][1], normal[row][2], 0.0f);
	setRegister(constants, FixedRegister::materialDiffuse, state.material[0]);
	setRegister(constants, FixedRegister::materialAmbient, state.material[1]);
	setRegister(constants, FixedRegister::materialSpecular, state.material[2]);
	setRegister(constants, FixedRegister::materialEmissive, state.material[3]);
	setRegister(constants, FixedRegister::materialPower, state.materialPower, 0.0f, 0.0f, 0.0f);
	float ambient[4];
	color(state.render[Render::ambient], ambient);
	setRegister(constants, FixedRegister::globalAmbient, ambient);
	for (size_t index = 0; index < state.lights.size() && index < fixedLightCount; ++index)
	{
		const auto &light = state.lights[index];
		const uint32_t base = FixedRegister::light + static_cast<uint32_t>(index) * FixedRegister::lightRegisters;
		float position[3], direction[3];
		for (unsigned i = 0; i < 3; ++i)
		{
			position[i] = light.position[0] * state.view[0][i] + light.position[1] * state.view[1][i] +
				light.position[2] * state.view[2][i] + state.view[3][i];
			direction[i] = light.direction[0] * state.view[0][i] + light.direction[1] * state.view[1][i] +
				light.direction[2] * state.view[2][i];
		}
		const float length = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
		const float scale = length > 0.0f ? 1.0f / length : 0.0f;
		setRegister(constants, base + FixedLight::position, position[0], position[1], position[2], 1.0f);
		setRegister(constants, base + FixedLight::direction, direction[0] * scale, direction[1] * scale, direction[2] * scale, 0.0f);
		setRegister(constants, base + FixedLight::diffuse, light.diffuse);
		setRegister(constants, base + FixedLight::specular, light.specular);
		setRegister(constants, base + FixedLight::ambient, light.ambient);
		setRegister(constants, base + FixedLight::attenuation, light.range, light.attenuation[0], light.attenuation[1],
			light.attenuation[2]);
		const float cosHalfTheta = light.theta == 0.0f ? 1.0f : std::cos(light.theta * 0.5f);
		const float cosHalfPhi = light.phi == 0.0f ? 1.0f : std::cos(light.phi * 0.5f);
		setRegister(constants, base + FixedLight::spot, light.falloff, cosHalfTheta, cosHalfPhi, 0.0f);
	}
}

void fixedVertexConstants(const FixedDrawState &state, Constants &constants)
{
	fixedVertexMemberConstants(state, constants);
	setTransposed(constants, FixedRegister::projection, state.projection);
	setRegister(constants, FixedRegister::viewport, state.viewport[0], state.viewport[1],
		state.viewport[2] != 0.0f ? 2.0f / state.viewport[2] : 0.0f, state.viewport[3] != 0.0f ? 2.0f / state.viewport[3] : 0.0f);
	setRegister(constants, FixedRegister::pointSize, bits(state.render[Render::pointSize]), bits(state.render[Render::pointSizeMin]),
		bits(state.render[Render::pointSizeMax]), 0.0f);
	setRegister(constants, FixedRegister::pointScale, bits(state.render[Render::pointScaleA]),
		bits(state.render[Render::pointScaleB]), bits(state.render[Render::pointScaleC]), state.viewport[3]);
	for (uint32_t stage = 0; stage < fixedStageCount; ++stage)
		setTransposed(constants, FixedRegister::textureMatrix + 4 * stage, state.texture[stage]);
	float mode = 0.0f;
	if (state.render[Render::fogEnable] && !state.render[Render::fogTableMode] && state.render[Render::fogVertexMode])
		mode = float(state.render[Render::fogVertexMode] + 1);
	setFog(state, constants, mode);
}

void fixedPixelConstants(const FixedDrawState &state, Constants &constants)
{
	float factor[4];
	color(state.render[Render::textureFactor], factor);
	setRegister(constants, FixedRegister::textureFactor, factor);
	float mode = 0.0f;
	if (tableFog(state))
		mode = float(state.render[Render::fogTableMode] + 1);
	else if (state.render[Render::fogEnable])
		mode = 1.0f;
	setFog(state, constants, mode);
	constants.setAlphaTest(state.render[Render::alphaTestEnable] != 0,
		static_cast<CompareFunction>(state.render[Render::alphaFunction]), state.render[Render::alphaReference] & 0xff);
	for (uint32_t stage = 0; stage < fixedStageCount && stage < bumpStageCount; ++stage)
	{
		for (unsigned i = 0; i < 4; ++i)
			constants.fixed.bumpMatrix[stage][i] = bits(state.stage[stage][Stage::bumpMatrix00 + i]);
		constants.fixed.bumpLuminance[stage][0] = bits(state.stage[stage][Stage::bumpScale]);
		constants.fixed.bumpLuminance[stage][1] = bits(state.stage[stage][Stage::bumpOffset]);
	}
}

}
