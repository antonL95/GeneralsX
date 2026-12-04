#pragma once

#include "retailfx.h"
#include "retailfxprogram.h"

#include "RetailShader/EffectState.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace RetailFX
{

struct ParameterValue
{
	RetailShader::ValueType type = RetailShader::ValueType::Other;
	std::vector<uint32_t> words;
};

using GetParameter = std::function<std::optional<ParameterValue>(std::string_view)>;

struct PreparedPass
{
	RetailShader::PassRecord record;
	std::vector<std::pair<RetailShader::StateInput, Program>> expressions;
	std::vector<RetailShader::StateInput> parameters;
};

RetailShader::ValueType stateValueType(ValueType type);
std::optional<std::vector<RetailShader::StateInput>> stateInputs(std::span<const State> states, std::string &error);
std::optional<PreparedPass> preparePass(const Pass &pass, std::string &error);
std::optional<RetailShader::PassRecord> evaluatePass(const PreparedPass &pass, const SetBinding &setBinding,
	const GetParameter &getParameter, std::string &error);

}
