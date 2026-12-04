#include "retailfxstate.h"

namespace RetailFX
{
namespace
{

constexpr uint32_t vertexShaderState = 146;
constexpr uint32_t pixelShaderState = 147;

bool shaderState(uint32_t operation)
{
	return operation == vertexShaderState || operation == pixelShaderState;
}

}

RetailShader::ValueType stateValueType(ValueType type)
{
	switch (type)
	{
		case ValueType::Bool: return RetailShader::ValueType::Bool;
		case ValueType::Int: return RetailShader::ValueType::Int;
		case ValueType::Float: return RetailShader::ValueType::Float;
		default: return RetailShader::ValueType::Other;
	}
}

std::optional<std::vector<RetailShader::StateInput>> stateInputs(std::span<const State> states, std::string &error)
{
	std::vector<RetailShader::StateInput> inputs;
	inputs.reserve(states.size());
	for (const auto &state : states)
	{
		RetailShader::StateInput input;
		input.operation = state.operation;
		input.index = state.index;
		input.type = stateValueType(state.value.type);
		input.words = state.value.words;
		if (state.resourceUsage == ResourceUsage::Parameter)
		{
			input.source = RetailShader::StateSource::Parameter;
			input.parameter = state.parameterReference;
		}
		else if (state.resourceUsage == ResourceUsage::ArraySelector)
		{
			if (!shaderState(state.operation))
			{
				error = "array selector on state " + std::to_string(state.operation);
				return std::nullopt;
			}
			input.source = RetailShader::StateSource::Parameter;
			input.parameter = state.parameterReference;
		}
		else if (state.resourceUsage == ResourceUsage::Program && !shaderState(state.operation))
		{
			input.source = RetailShader::StateSource::Program;
			input.program = state.resource;
		}
		inputs.push_back(std::move(input));
	}
	return inputs;
}

std::optional<PreparedPass> preparePass(const Pass &pass, std::string &error)
{
	auto inputs = stateInputs(pass.states, error);
	if (!inputs)
		return std::nullopt;
	PreparedPass prepared;
	prepared.record = RetailShader::decodePass(*inputs);
	for (auto &deferred : prepared.record.deferred)
	{
		auto &input = deferred.input;
		if (input.source == RetailShader::StateSource::Parameter)
		{
			prepared.parameters.push_back(std::move(input));
			continue;
		}
		auto program = readStateProgram(input.program);
		if (!program)
		{
			error = "unreadable expression for state " + std::to_string(input.operation);
			return std::nullopt;
		}
		input.program.clear();
		prepared.expressions.emplace_back(std::move(input), std::move(*program));
	}
	prepared.record.deferred.clear();
	return prepared;
}

std::optional<RetailShader::PassRecord> evaluatePass(const PreparedPass &pass, const SetBinding &setBinding,
	const GetParameter &getParameter, std::string &error)
{
	RetailShader::PassRecord record = pass.record;
	for (const auto &[input, program] : pass.expressions)
	{
		Registers registers;
		if (!fillRegisters(program, setBinding, registers))
		{
			error = "expression for state " + std::to_string(input.operation) + " did not evaluate";
			return std::nullopt;
		}
		RetailShader::applyState(record, input, RetailShader::wordFromResult(input.type, registers.floats[0][0]));
	}
	for (const auto &input : pass.parameters)
	{
		const auto value = getParameter ? getParameter(input.parameter) : std::nullopt;
		if (!value || value->words.empty())
		{
			error = "no value for parameter " + input.parameter;
			return std::nullopt;
		}
		RetailShader::applyState(record, input, RetailShader::convertWord(input.type, value->type, value->words[0]));
	}
	return record;
}

}
