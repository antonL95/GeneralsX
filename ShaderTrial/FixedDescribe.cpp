#include "FixedDescribe.h"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace ShaderTrial
{
namespace
{

constexpr uint32_t alphaTestEnable = 15, alphaReference = 24, alphaFunction = 25;
constexpr uint32_t fogEnable = 28, specularEnable = 29, fogTableMode = 35, rangeFogEnable = 48;
constexpr uint32_t lighting = 137, fogVertexMode = 140, colorVertex = 141, localViewer = 142, normalizeNormals = 143;
constexpr uint32_t diffuseSource = 145, specularSource = 146, ambientSource = 147, emissiveSource = 148;
constexpr uint32_t pointScaleEnable = 157, pointSpriteEnable = 156;
constexpr uint32_t colorOp = 1, colorArg1 = 2, colorArg2 = 3, alphaOp = 4, alphaArg1 = 5, alphaArg2 = 6;
constexpr uint32_t texCoordIndex = 11, transformFlags = 24, colorArg0 = 26, alphaArg0 = 27, resultArg = 28;

std::string name(const std::map<uint32_t, const char *> &names, uint32_t value)
{
	const auto found = names.find(value);
	return found == names.end() ? std::to_string(value) : std::string(found->second);
}

const std::map<uint32_t, const char *> operations = {{1, "disable"}, {2, "arg1"}, {3, "arg2"}, {4, "mod"}, {5, "mod2x"},
	{6, "mod4x"}, {7, "add"}, {8, "addsigned"}, {9, "addsigned2x"}, {10, "sub"}, {11, "addsmooth"}, {12, "blenddiffusea"},
	{13, "blendtexa"}, {14, "blendfactora"}, {15, "blendtexapm"}, {16, "blendcurrenta"}, {17, "premod"}, {18, "modaaddc"},
	{19, "modcadda"}, {20, "modinvaaddc"}, {21, "modinvcadda"}, {22, "bump"}, {23, "bumpl"}, {24, "dot3"}, {25, "madd"},
	{26, "lerp"}};
const std::map<uint32_t, const char *> arguments = {{0, "diffuse"}, {1, "current"}, {2, "texture"}, {3, "factor"},
	{4, "specular"}, {5, "temp"}, {6, "constant"}};
const std::map<uint32_t, const char *> sources = {{0, "vertex"}, {1, "cnormal"}, {2, "cposition"}, {3, "creflect"},
	{4, "sphere"}};
const std::map<uint32_t, const char *> lightKinds = {{1, "point"}, {2, "spot"}, {3, "dir"}};
const std::map<uint32_t, const char *> materialSources = {{0, "mat"}, {1, "c1"}, {2, "c2"}};
const std::map<uint32_t, const char *> fogModes = {{0, "none"}, {1, "exp"}, {2, "exp2"}, {3, "linear"}};
const std::map<uint32_t, const char *> compares = {{1, "never"}, {2, "less"}, {3, "equal"}, {4, "lessequal"},
	{5, "greater"}, {6, "notequal"}, {7, "greaterequal"}, {8, "always"}};
const std::map<uint32_t, const char *> typeSizes = {{0, "1"}, {1, "2"}, {2, "3"}, {3, "4"}, {4, "4"}};

std::string argument(uint32_t value)
{
	std::string text = name(arguments, value & 0xf);
	if (value & 0x10)
		text = "1-" + text;
	if (value & 0x20)
		text += ".a";
	return text;
}

uint32_t activeStages(const RetailShader::FixedDrawState &state)
{
	uint32_t count = 0;
	while (count < 8 && count < RetailShader::fixedStageCount && state.stage[count][colorOp] != 1)
		++count;
	return count;
}

}

std::string describeFixedVertex(const RetailShader::FixedDrawState &state, bool pixelFixed)
{
	const auto &rs = state.render;
	std::map<std::pair<uint32_t, uint32_t>, uint32_t> usage;
	for (const auto &element : state.elements)
		usage.emplace(std::make_pair(element.usage, element.index), element.type);
	const bool screen = usage.count({9, 0}) != 0;
	std::vector<std::string> parts{screen ? "screen" : "object"};
	std::string flags;
	for (const auto &[flag, key] : {std::pair<const char *, std::pair<uint32_t, uint32_t>>{"normal", {3, 0}},
			 {"diffuse", {10, 0}}, {"specular", {10, 1}}})
		if (usage.count(key))
			flags += (flags.empty() ? "" : "+") + std::string(flag);
	if (!flags.empty())
		parts.push_back(flags);
	std::string sizes;
	for (uint32_t index = 0; index < 8; ++index)
	{
		const auto found = usage.find({5, index});
		if (found == usage.end())
			sizes += "0";
		else
			sizes += typeSizes.count(found->second) ? typeSizes.at(found->second) : "?";
	}
	while (!sizes.empty() && sizes.back() == '0')
		sizes.pop_back();
	parts.push_back("tc=" + (sizes.empty() ? std::string("-") : sizes));
	if (rs[lighting] && !screen)
	{
		std::vector<std::string> kinds;
		for (const auto &light : state.lights)
			kinds.push_back(lightKinds.count(light.type) ? lightKinds.at(light.type) : "?");
		std::sort(kinds.begin(), kinds.end());
		std::string light = "lit[";
		for (size_t i = 0; i < kinds.size(); ++i)
			light += (i ? "," : "") + kinds[i];
		light += "]";
		if (rs[specularEnable])
			light += "+spec";
		if (rs[localViewer])
			light += "+local";
		if (rs[normalizeNormals])
			light += "+norm";
		if (rs[colorVertex])
		{
			light += " src=";
			const uint32_t order[] = {diffuseSource, ambientSource, specularSource, emissiveSource};
			for (size_t i = 0; i < 4; ++i)
				light += (i ? "/" : "") + (materialSources.count(rs[order[i]]) ? std::string(materialSources.at(rs[order[i]])) : "?");
		}
		else
			light += " src=material";
		parts.push_back(light);
	}
	const uint32_t count = pixelFixed ? activeStages(state) : 8;
	for (uint32_t stage = 0; stage < count && stage < RetailShader::fixedStageCount; ++stage)
	{
		const uint32_t index = state.stage[stage][texCoordIndex];
		const uint32_t transform = state.stage[stage][transformFlags];
		const std::string source = name(sources, index >> 16);
		std::string text = "s" + std::to_string(stage) + ":" + (source == "vertex" ? "tc" : source) + std::to_string(index & 0xffff);
		if (transform & 0xff)
			text += "*m" + std::to_string(transform & 0xff);
		if (transform & 0x100)
			text += "/p";
		parts.push_back(text);
	}
	if (rs[fogEnable] && rs[rangeFogEnable] && !rs[fogTableMode])
		parts.push_back("rangefog");
	if (state.points)
		parts.push_back(std::string("points") + (rs[pointScaleEnable] ? "+scale" : ""));
	std::string result;
	for (const auto &part : parts)
		result += (result.empty() ? "" : " ") + part;
	return result;
}

std::string describeFixedPixel(const RetailShader::FixedDrawState &state)
{
	std::vector<std::string> parts;
	for (uint32_t stage = 0; stage < activeStages(state); ++stage)
	{
		const auto &tss = state.stage[stage];
		const std::string color = name(operations, tss[colorOp]);
		const std::string alpha = name(operations, tss[alphaOp]);
		std::string colorArgs = argument(tss[colorArg1]) + "," + argument(tss[colorArg2]);
		if (tss[colorOp] == 25 || tss[colorOp] == 26)
			colorArgs = argument(tss[colorArg0]) + "," + colorArgs;
		std::string alphaArgs = argument(tss[alphaArg1]) + "," + argument(tss[alphaArg2]);
		if (tss[alphaOp] == 25 || tss[alphaOp] == 26)
			alphaArgs = argument(tss[alphaArg0]) + "," + alphaArgs;
		std::string text = "s" + std::to_string(stage) + ":" + color + "(" + colorArgs + ")/" +
			(alpha == "disable" ? alpha : alpha + "(" + alphaArgs + ")");
		if (tss[resultArg] == 5)
			text += ">temp";
		if (tss[transformFlags] & 0x100)
			text += "/p";
		if (state.textures[stage] == RetailShader::TextureKind::Volume)
			text += "[vol]";
		parts.push_back(text);
	}
	if (parts.empty())
		parts.push_back("nostages");
	if (state.render[specularEnable])
		parts.push_back("+specular");
	if (state.points && state.render[pointSpriteEnable])
		parts.push_back("sprite");
	std::string result;
	for (const auto &part : parts)
		result += (result.empty() ? "" : " ") + part;
	return result;
}

std::string describeFog(const RetailShader::FixedDrawState &state)
{
	const auto &rs = state.render;
	std::string fog = "off";
	if (rs[fogEnable])
	{
		fog = rs[fogTableMode] ? "table-" + name(fogModes, rs[fogTableMode]) : "vertex-" + name(fogModes, rs[fogVertexMode]);
		if (rs[rangeFogEnable])
			fog += "+range";
	}
	return "fog=" + fog;
}

std::string describeAlphaTest(const RetailShader::FixedDrawState &state)
{
	const auto &rs = state.render;
	if (!rs[alphaTestEnable])
		return "alphatest=off";
	return "alphatest=" + name(compares, rs[alphaFunction]) + " " + std::to_string(rs[alphaReference]);
}

}
