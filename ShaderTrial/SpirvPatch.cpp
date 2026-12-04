#include "SpirvPatch.h"

#include <cstddef>

namespace ShaderTrial
{
namespace
{

constexpr uint32_t opEntryPoint = 15;
constexpr uint32_t opTypePointer = 32;
constexpr uint32_t opConstantNull = 46;
constexpr uint32_t opVariable = 59;
constexpr uint32_t opAccessChain = 65;
constexpr uint32_t opInBoundsAccessChain = 66;
constexpr uint32_t opDecorate = 71;
constexpr uint32_t storageInput = 1;
constexpr uint32_t storagePrivate = 6;
constexpr uint32_t decorationLocation = 30;
constexpr size_t headerWords = 5;

uint32_t opcodeAt(const std::vector<uint32_t> &code, size_t at)
{
	return code[at] & 0xffffu;
}

size_t lengthAt(const std::vector<uint32_t> &code, size_t at)
{
	return code[at] >> 16;
}

uint32_t instruction(uint32_t opcode, size_t words)
{
	return static_cast<uint32_t>(words << 16) | opcode;
}

}

bool zeroUnwrittenInput(std::vector<uint32_t> &code, uint32_t location, std::string &error)
{
	if (code.size() < headerWords)
	{
		error = "SPIR-V too short";
		return false;
	}
	std::vector<uint32_t> candidates;
	for (size_t at = headerWords; at < code.size(); at += lengthAt(code, at))
		if (opcodeAt(code, at) == opDecorate && code[at + 2] == decorationLocation && code[at + 3] == location)
			candidates.push_back(code[at + 1]);

	size_t variableAt = 0;
	uint32_t variable = 0, pointerType = 0;
	for (size_t at = headerWords; at < code.size() && !variable; at += lengthAt(code, at))
		if (opcodeAt(code, at) == opVariable && code[at + 3] == storageInput)
			for (const uint32_t candidate : candidates)
				if (code[at + 2] == candidate)
				{
					variableAt = at;
					variable = candidate;
					pointerType = code[at + 1];
				}
	if (!variable)
		return true;

	uint32_t pointee = 0;
	for (size_t at = headerWords; at < code.size(); at += lengthAt(code, at))
	{
		const uint32_t opcode = opcodeAt(code, at);
		if (opcode == opTypePointer && code[at + 1] == pointerType)
			pointee = code[at + 3];
		if ((opcode == opAccessChain || opcode == opInBoundsAccessChain) && code[at + 3] == variable)
		{
			error = "input at location " + std::to_string(location) + " is accessed through an access chain";
			return false;
		}
	}
	if (!pointee)
	{
		error = "pointer type of the input not found";
		return false;
	}

	const uint32_t privatePointer = code[3]++;
	const uint32_t zero = code[3]++;
	std::vector<uint32_t> patched(code.begin(), code.begin() + headerWords);
	for (size_t at = headerWords; at < code.size(); at += lengthAt(code, at))
	{
		const uint32_t opcode = opcodeAt(code, at);
		const size_t length = lengthAt(code, at);
		if (opcode == opDecorate && code[at + 1] == variable)
			continue;
		if (opcode == opEntryPoint)
		{
			size_t nameEnd = 3;
			while (nameEnd < length && (code[at + nameEnd] >> 24) != 0)
				++nameEnd;
			std::vector<uint32_t> entry(code.begin() + static_cast<std::ptrdiff_t>(at + 1),
				code.begin() + static_cast<std::ptrdiff_t>(at + nameEnd + 1));
			for (size_t i = nameEnd + 1; i < length; ++i)
				if (code[at + i] != variable)
					entry.push_back(code[at + i]);
			patched.push_back(instruction(opEntryPoint, entry.size() + 1));
			patched.insert(patched.end(), entry.begin(), entry.end());
			continue;
		}
		if (at == variableAt)
		{
			patched.insert(patched.end(), {instruction(opTypePointer, 4), privatePointer, storagePrivate, pointee});
			patched.insert(patched.end(), {instruction(opConstantNull, 3), pointee, zero});
			patched.insert(patched.end(), {instruction(opVariable, 5), privatePointer, variable, storagePrivate, zero});
			continue;
		}
		patched.insert(patched.end(), code.begin() + static_cast<std::ptrdiff_t>(at),
			code.begin() + static_cast<std::ptrdiff_t>(at + length));
	}
	code = std::move(patched);
	return true;
}

}
