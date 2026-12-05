#include "SpirvReflect.h"

#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

namespace ShaderTrial
{

namespace
{

constexpr uint32_t opName = 5;
constexpr uint32_t opMemberName = 6;
constexpr uint32_t opEntryPoint = 15;
constexpr uint32_t opExecutionMode = 16;
constexpr uint32_t opCapability = 17;
constexpr uint32_t opTypeVoid = 19;
constexpr uint32_t opTypeBool = 20;
constexpr uint32_t opTypeInt = 21;
constexpr uint32_t opTypeFloat = 22;
constexpr uint32_t opTypeVector = 23;
constexpr uint32_t opTypeMatrix = 24;
constexpr uint32_t opTypeImage = 25;
constexpr uint32_t opTypeSampler = 26;
constexpr uint32_t opTypeSampledImage = 27;
constexpr uint32_t opTypeArray = 28;
constexpr uint32_t opTypeStruct = 30;
constexpr uint32_t opTypePointer = 32;
constexpr uint32_t opConstant = 43;
constexpr uint32_t opVariable = 59;
constexpr uint32_t opDecorate = 71;
constexpr uint32_t opMemberDecorate = 72;

constexpr uint32_t decorationBuiltIn = 11;
constexpr uint32_t decorationLocation = 30;
constexpr uint32_t decorationBinding = 33;
constexpr uint32_t storageUniformConstant = 0;
constexpr uint32_t storageInput = 1;
constexpr uint32_t storageOutput = 3;
constexpr uint32_t storageFunction = 7;

struct Module
{
	std::map<uint32_t, std::vector<uint32_t>> types;
	std::map<uint32_t, uint32_t> constants;
	std::map<uint32_t, std::set<std::vector<uint32_t>>> decorations;
	std::map<std::pair<uint32_t, uint32_t>, std::set<std::vector<uint32_t>>> memberDecorations;
	std::map<uint32_t, std::pair<uint32_t, uint32_t>> variables;
	std::set<uint32_t> capabilities;
	std::vector<std::vector<uint32_t>> entryPoints;
	std::set<std::vector<uint32_t>> executionModes;
};

std::string number(uint32_t value)
{
	return std::to_string(value);
}

std::string decorationText(const std::set<std::vector<uint32_t>> &set)
{
	std::string result;
	for (const auto &decoration : set)
	{
		result += " @" + number(decoration[0]);
		for (size_t i = 1; i < decoration.size(); ++i)
			result += ":" + number(decoration[i]);
	}
	return result;
}

std::string typeText(const Module &module, uint32_t id, int depth = 0)
{
	if (depth > 16)
		throw std::runtime_error("type nesting too deep");
	const auto found = module.types.find(id);
	if (found == module.types.end())
		throw std::runtime_error("unknown type id " + number(id));
	const auto &type = found->second;
	const auto decorations = [&]() {
		const auto d = module.decorations.find(id);
		return d == module.decorations.end() ? std::string() : decorationText(d->second);
	};
	switch (type[0])
	{
		case opTypeVoid: return "void";
		case opTypeBool: return "bool";
		case opTypeInt: return (type[3] ? "i" : "u") + number(type[2]);
		case opTypeFloat: return "f" + number(type[2]);
		case opTypeVector: return "vec" + number(type[3]) + "<" + typeText(module, type[2], depth + 1) + ">";
		case opTypeMatrix: return "mat" + number(type[3]) + "<" + typeText(module, type[2], depth + 1) + ">";
		case opTypeImage:
			return "image<" + typeText(module, type[2], depth + 1) + " dim" + number(type[3]) + " depth" + number(type[4]) +
				" arrayed" + number(type[5]) + " ms" + number(type[6]) + " sampled" + number(type[7]) + " format" +
				number(type[8]) + ">";
		case opTypeSampler: return "sampler";
		case opTypeSampledImage: return "sampled<" + typeText(module, type[2], depth + 1) + ">";
		case opTypeArray:
		{
			const auto length = module.constants.find(type[3]);
			if (length == module.constants.end())
				throw std::runtime_error("array length is not a constant");
			return "array<" + typeText(module, type[2], depth + 1) + " x" + number(length->second) + decorations() + ">";
		}
		case opTypeStruct:
		{
			std::string result = "struct" + decorations() + "{";
			for (size_t member = 2; member < type.size(); ++member)
			{
				result += " [" + number(uint32_t(member - 2)) + "]" + typeText(module, type[member], depth + 1);
				const auto d = module.memberDecorations.find({id, uint32_t(member - 2)});
				if (d != module.memberDecorations.end())
					result += decorationText(d->second);
				result += ";";
			}
			return result + " }";
		}
		case opTypePointer: return "ptr" + number(type[2]) + "<" + typeText(module, type[3], depth + 1) + ">";
	}
	throw std::runtime_error("unsupported type opcode " + number(type[0]));
}

Module parse(const std::vector<uint32_t> &code)
{
	if (code.size() < 5 || code[0] != 0x07230203)
		throw std::runtime_error("not a SPIR-V module");
	Module module;
	for (size_t at = 5; at < code.size();)
	{
		const uint32_t count = code[at] >> 16;
		const uint32_t opcode = code[at] & 0xffff;
		if (count == 0 || at + count > code.size())
			throw std::runtime_error("broken instruction at word " + number(uint32_t(at)));
		const std::vector<uint32_t> words(code.begin() + at, code.begin() + at + count);
		switch (opcode)
		{
			case opCapability: module.capabilities.insert(words[1]); break;
			case opEntryPoint: module.entryPoints.push_back(words); break;
			case opExecutionMode: module.executionModes.insert(std::vector<uint32_t>(words.begin() + 2, words.end())); break;
			case opTypeVoid: case opTypeBool: case opTypeInt: case opTypeFloat: case opTypeVector: case opTypeMatrix:
			case opTypeImage: case opTypeSampler: case opTypeSampledImage: case opTypeArray: case opTypeStruct:
			case opTypePointer:
			{
				std::vector<uint32_t> type{opcode};
				type.insert(type.end(), words.begin() + 1, words.end());
				module.types[words[1]] = type;
				break;
			}
			case opConstant:
				if (count >= 4)
					module.constants[words[2]] = words[3];
				break;
			case opVariable:
				if (words[3] != storageFunction)
					module.variables[words[2]] = {words[1], words[3]};
				break;
			case opDecorate:
				module.decorations[words[1]].insert(std::vector<uint32_t>(words.begin() + 2, words.end()));
				break;
			case opMemberDecorate:
				module.memberDecorations[{words[1], words[2]}].insert(std::vector<uint32_t>(words.begin() + 3, words.end()));
				break;
			case opName: case opMemberName: break;
		}
		at += count;
	}
	return module;
}

std::vector<uint32_t> entryInterface(const std::vector<uint32_t> &entry)
{
	size_t at = 3;
	while (at < entry.size())
	{
		const uint32_t word = entry[at++];
		if ((word & 0xff000000u) == 0 || (word & 0x00ff0000u) == 0 || (word & 0x0000ff00u) == 0 || (word & 0x000000ffu) == 0)
			break;
	}
	return std::vector<uint32_t>(entry.begin() + at, entry.end());
}

}

std::optional<std::string> describeInterface(const std::vector<uint32_t> &code, std::string &error)
{
	try
	{
		const Module module = parse(code);
		if (module.entryPoints.size() != 1)
			throw std::runtime_error("expected one entry point, found " + number(uint32_t(module.entryPoints.size())));
		const auto &entry = module.entryPoints.front();
		std::string result = "model " + number(entry[1]) + "\n";
		for (const auto capability : module.capabilities)
			result += "capability " + number(capability) + "\n";
		for (const auto &mode : module.executionModes)
		{
			result += "mode";
			for (const auto word : mode)
				result += " " + number(word);
			result += "\n";
		}
		const auto interface = entryInterface(entry);
		const std::set<uint32_t> listed(interface.begin(), interface.end());
		std::vector<std::string> lines;
		for (const auto &[id, variable] : module.variables)
		{
			const auto [pointer, storage] = variable;
			const auto d = module.decorations.find(id);
			std::string line = "var storage" + number(storage) + (listed.count(id) ? " listed" : "") +
				(d == module.decorations.end() ? std::string() : decorationText(d->second)) + " " + typeText(module, pointer);
			lines.push_back(line);
		}
		std::sort(lines.begin(), lines.end());
		for (const auto &line : lines)
			result += line + "\n";
		return result;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}


std::optional<StageInterface> stageInterface(const std::vector<uint32_t> &code, std::string &error)
{
	try
	{
		const Module module = parse(code);
		StageInterface result;
		for (const auto &[id, variable] : module.variables)
		{
			const auto [pointer, storage] = variable;
			const auto decorations = module.decorations.find(id);
			const auto pointee = module.types.at(pointer).at(3);
			if (storage == storageUniformConstant)
			{
				const auto &type = module.types.at(pointee);
				if (type[0] != opTypeSampledImage)
					throw std::runtime_error("uniform constant that is not a sampled image");
				SamplerBinding sampler;
				sampler.dim = module.types.at(type[2]).at(3);
				bool bound = false;
				if (decorations != module.decorations.end())
					for (const auto &decoration : decorations->second)
						if (decoration[0] == decorationBinding)
						{
							sampler.binding = decoration[1];
							bound = true;
						}
				if (!bound)
					throw std::runtime_error("sampler without binding");
				result.samplers.push_back(sampler);
				continue;
			}
			if (storage != storageInput && storage != storageOutput)
				continue;
			if (decorations == module.decorations.end())
				continue;
			StageVariable stage;
			bool located = false;
			for (const auto &decoration : decorations->second)
			{
				if (decoration[0] == decorationBuiltIn)
				{
					located = false;
					break;
				}
				if (decoration[0] == decorationLocation)
				{
					stage.location = decoration[1];
					located = true;
				}
				else
					stage.decorations.push_back(decoration);
			}
			if (!located)
				continue;
			const auto &type = module.types.at(pointee);
			if (type[0] == opTypeVector)
				stage.components = type[3];
			else if (type[0] != opTypeFloat)
				throw std::runtime_error("stage variable at location " + number(stage.location) + " is not float");
			(storage == storageInput ? result.inputs : result.outputs).push_back(stage);
		}
		const auto byLocation = [](const StageVariable &a, const StageVariable &b) { return a.location < b.location; };
		std::sort(result.inputs.begin(), result.inputs.end(), byLocation);
		std::sort(result.outputs.begin(), result.outputs.end(), byLocation);
		std::sort(result.samplers.begin(), result.samplers.end(),
			[](const SamplerBinding &a, const SamplerBinding &b) { return a.binding < b.binding; });
		return result;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

}
