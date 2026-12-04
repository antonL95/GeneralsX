#include "Big.h"
#include "Effects.h"
#include "RetailShader/EffectState.h"

#include <cctype>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{

using namespace RetailShader;

struct Tally
{
	unsigned count = 0;
	std::set<std::string> effects;
	std::map<std::string, unsigned> values;
};

bool effectEntry(const std::string &name)
{
	std::string lower = name;
	for (auto &c : lower)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return lower.ends_with(".fx") || lower.ends_with(".fxo");
}

std::string baseName(const std::string &name)
{
	const auto slash = name.find_last_of("\\/");
	return slash == std::string::npos ? name : name.substr(slash + 1);
}

StateInput inputOf(const RetailFX::State &state)
{
	StateInput input;
	input.operation = state.operation;
	input.index = state.index;
	input.words = state.value.words;
	if (state.resourceUsage == RetailFX::ResourceUsage::Parameter || state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
	{
		input.source = StateSource::Parameter;
		input.parameter = state.parameterReference;
	}
	else if (state.resourceUsage == RetailFX::ResourceUsage::Program &&
		state.operation != 146 && state.operation != 147)
	{
		input.source = StateSource::Program;
		input.program = state.resource;
	}
	return input;
}

std::string valueText(const StateInput &input)
{
	if (input.source == StateSource::Parameter)
		return "param:" + input.parameter;
	if (input.source == StateSource::Program)
		return "expression";
	if (input.words.size() != 1)
		return std::to_string(input.words.size()) + " words";
	char text[16];
	std::snprintf(text, sizeof(text), "0x%x", input.words[0]);
	return text;
}

void count(std::map<std::string, Tally> &tallies, const std::string &key, const std::string &effect, const std::string &value)
{
	auto &tally = tallies[key];
	++tally.count;
	tally.effects.insert(effect);
	++tally.values[value];
}

void record(std::map<std::string, Tally> &tallies, const std::string &scope, const std::vector<StateNote> &notes,
	const std::vector<StateInput> &inputs, const std::string &effect)
{
	for (size_t i = 0; i < notes.size() && i < inputs.size(); ++i)
	{
		const auto &note = notes[i];
		const std::string key = scope + "\t" + effectState(note.operation).name + "\t" + dispositionName(note.disposition) +
			"\t" + note.reason;
		count(tallies, key, effect, valueText(inputs[i]));
	}
}

}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <archive>...\n", argv[0]);
		return 2;
	}
	std::map<std::string, Tally> tallies;
	std::set<std::string> seen;
	unsigned effects = 0, techniques = 0, passes = 0;
	for (int i = 1; i < argc; ++i)
	{
		std::string error;
		const auto archive = ShaderTrial::BigArchive::open(argv[i], error);
		if (!archive)
		{
			std::fprintf(stderr, "%s: %s\n", argv[i], error.c_str());
			return 1;
		}
		for (const auto &member : archive->members())
		{
			if (!effectEntry(member.name) || !seen.insert(baseName(member.name)).second)
				continue;
			const auto effect = ShaderTrial::loadEffect(*archive, member.name, error);
			if (!effect)
			{
				std::printf("unparsed\t%s\t%s\n", member.name.c_str(), error.c_str());
				continue;
			}
			++effects;
			const std::string name = baseName(member.name);
			for (const auto &technique : effect->techniques)
			{
				++techniques;
				for (const auto &pass : technique.passes)
				{
					++passes;
					std::vector<StateInput> inputs;
					for (const auto &state : pass.states)
						inputs.push_back(inputOf(state));
					const auto decoded = decodePass(inputs);
					record(tallies, "pass", decoded.notes, inputs, name);
				}
			}
			for (const auto &parameter : effect->parameters)
			{
				if (parameter.value.samplerStates.empty())
					continue;
				std::vector<StateInput> inputs;
				for (const auto &state : parameter.value.samplerStates)
					inputs.push_back(inputOf(state));
				std::vector<StateNote> notes;
				std::vector<DeferredState> deferred;
				decodeSampler(inputs, notes, deferred);
				record(tallies, "sampler", notes, inputs, name);
			}
		}
	}
	for (const auto &[key, tally] : tallies)
	{
		std::string values;
		unsigned shown = 0;
		for (const auto &[value, n] : tally.values)
			if (shown++ < 6)
				values += (values.empty() ? "" : " ") + value + "x" + std::to_string(n);
		if (tally.values.size() > 6)
			values += " +" + std::to_string(tally.values.size() - 6);
		std::printf("state\t%s\tcount=%u\teffects=%zu\t%s\n", key.c_str(), tally.count, tally.effects.size(), values.c_str());
	}
	std::printf("summary\teffects=%u\ttechniques=%u\tpasses=%u\n", effects, techniques, passes);
	return 0;
}
