#include "Effects.h"

#include <algorithm>

namespace ShaderTrial
{

std::optional<RetailFX::Effect> loadEffect(const BigArchive &archive, std::string_view member, std::string &error)
{
	const auto bytes = archive.read(member);
	if (!bytes)
	{
		error = "member not found";
		return std::nullopt;
	}
	return RetailFX::parse(*bytes, error);
}

const std::vector<uint8_t> *arrayElement(const RetailFX::Effect &effect, std::string_view array, unsigned index)
{
	const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
		[&](const auto &item) { return item.value.name == array; });
	if (parameter == effect.parameters.end() || index >= parameter->value.elements.size())
		return nullptr;
	const auto object = parameter->value.elements[index].object;
	if (!object || *object >= effect.objects.size())
		return nullptr;
	return &effect.objects[*object];
}

std::vector<uint32_t> tokensOf(const std::vector<uint8_t> &bytes)
{
	std::vector<uint32_t> tokens(bytes.size() / 4);
	for (size_t i = 0; i < tokens.size(); ++i)
		tokens[i] = uint32_t(bytes[i * 4]) | uint32_t(bytes[i * 4 + 1]) << 8 |
			uint32_t(bytes[i * 4 + 2]) << 16 | uint32_t(bytes[i * 4 + 3]) << 24;
	return tokens;
}

}
