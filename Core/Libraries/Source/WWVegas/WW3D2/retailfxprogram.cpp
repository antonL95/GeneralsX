#include "retailfxprogram.h"
#include "w3dfxmaterial.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace RetailFX
{
namespace
{

using Words = std::span<const uint32_t>;

constexpr uint32_t constantTable = 0x42415443;
constexpr uint32_t preshaderChunk = 0x53455250;
constexpr uint32_t literalTable = 0x54494c43;
constexpr uint32_t expressionList = 0x434c5846;
constexpr uint32_t preshaderInfo = 0x49535250;
constexpr size_t maxDecodedProgramBytes = 512 * 1024;

enum class ShaderStage { Vertex11, Vertex20, Vertex30, Pixel20, Pixel30 };

enum class RegisterClass : uint32_t
{
	Temporary, Input, Constant, Texture, RasterOutput, AttributeOutput, TexcoordOutput, Integer,
	ColorOutput = 8, DepthOutput, Sampler, Boolean = 14
};

bool spend(size_t &remaining, size_t bytes)
{
	if (bytes > remaining)
		return false;
	remaining -= bytes;
	return true;
}

unsigned floatRegisterCount(ShaderStage stage)
{
	switch (stage)
	{
		case ShaderStage::Vertex11: return 96;
		case ShaderStage::Vertex20: case ShaderStage::Vertex30: return 256;
		case ShaderStage::Pixel20: return 32;
		case ShaderStage::Pixel30: return 224;
	}
	return 0;
}

bool isPixel(ShaderStage stage)
{
	return stage == ShaderStage::Pixel20 || stage == ShaderStage::Pixel30;
}

bool isShaderModelThree(ShaderStage stage)
{
	return stage == ShaderStage::Vertex30 || stage == ShaderStage::Pixel30;
}

uint32_t readWord(std::span<const uint8_t> bytes)
{
	return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
}

std::string readName(Words table, size_t offset)
{
	std::string name;
	for (; offset / 4 < table.size() && name.size() < 255; ++offset)
	{
		const auto byte = static_cast<char>(table[offset / 4] >> (offset % 4 * 8));
		if (!byte)
			return name;
		name.push_back(byte);
	}
	return {};
}

bool readBindings(Words table, std::vector<Binding> &bindings, size_t &remaining,
	std::optional<ShaderStage> stage = {})
{
	if (table.size() < 7 || table[0] != 28 || table[4] % 4)
		return false;
	const size_t start = table[4] / 4;
	const size_t count = table[3];
	if (start > table.size() || count > (table.size() - start) / 5 || count > 256 ||
		!spend(remaining, count * sizeof(Binding)))
		return false;
	bindings.reserve(count);
	for (size_t i = 0; i < count; ++i)
	{
		const auto entry = table.subspan(start + i * 5, 5);
		Binding binding{readName(table, entry[0]), entry[1] & 0xffffu, entry[1] >> 16, entry[2] & 0xffffu, {}};
		const unsigned limit = binding.bank == 2 ? (stage ? floatRegisterCount(*stage) : 256) : 16;
		if (binding.name.empty() || binding.bank > 3 || !binding.count ||
			binding.first + binding.count > limit || binding.bank == 1 ||
			(stage && isPixel(*stage) && binding.bank == 0) ||
			(stage && !isPixel(*stage) && binding.bank == 3) ||
			!spend(remaining, binding.name.capacity() + 1))
			return false;
		if (entry[4] && binding.bank != 3)
		{
			const size_t offset = entry[4] / 4;
			const size_t defaults = binding.count * (binding.bank == 2 ? 4u : 1u);
			if (entry[4] % 4 || offset > table.size() || defaults > table.size() - offset ||
				!spend(remaining, defaults * sizeof(uint32_t)))
				return false;
			binding.defaults.assign(table.begin() + offset, table.begin() + offset + defaults);
		}
		bindings.push_back(std::move(binding));
	}
	return true;
}

Words takeComment(Words &words)
{
	const size_t size = (words.front() >> 16) & 0x7fff;
	if (!size || size >= words.size())
		return {};
	const auto chunk = words.subspan(1, size);
	words = words.subspan(size + 1);
	return chunk;
}

size_t shaderOperands(uint32_t opcode)
{
	switch (opcode)
	{
		case 0x00: case 0x27: case 0x2a: case 0x2b: return 0;
		case 0x26: case 0x28: return 1;
		case 0x01: case 0x06: case 0x07: case 0x0e: case 0x0f: case 0x10:
		case 0x13: case 0x1f: case 0x24: case 0x29: case 0x2e: return 2;
		case 0x02: case 0x03: case 0x05: case 0x08: case 0x09: case 0x0a:
		case 0x0b: case 0x0c: case 0x0d: case 0x11: case 0x20: case 0x42:
			return 3;
		case 0x04: case 0x12: case 0x25: case 0x58: return 4;
		case 0x30: case 0x51: return 5;
		default: return 16;
	}
}

RegisterClass registerClass(uint32_t token)
{
	return static_cast<RegisterClass>(((token >> 28) & 7u) | ((token >> 8) & 24u));
}

unsigned registerIndex(uint32_t token)
{
	return token & 0x7ffu;
}

bool validSource(uint32_t token, ShaderStage stage)
{
	const auto index = registerIndex(token);
	const bool pixel = isPixel(stage);
	const unsigned modifier = (token >> 24) & 0xfu;
	if (modifier > (pixel ? 12u : 1u))
		return false;
	switch (registerClass(token))
	{
		case RegisterClass::Temporary: return index < (isShaderModelThree(stage) ? 32u : 12u);
		case RegisterClass::Input: return index < (stage == ShaderStage::Pixel30 ? 10u : pixel ? 2u : 16u);
		case RegisterClass::Constant: return index < floatRegisterCount(stage);
		case RegisterClass::Texture: return stage == ShaderStage::Pixel20 && index < 8;
		default: return false;
	}
}

bool validDestination(uint32_t token, ShaderStage stage)
{
	if (!(token & 0x000f0000u))
		return false;
	const auto index = registerIndex(token);
	const bool pixel = isPixel(stage);
	switch (registerClass(token))
	{
		case RegisterClass::Temporary: return index < (isShaderModelThree(stage) ? 32u : 12u);
		case RegisterClass::RasterOutput: return !pixel && stage != ShaderStage::Vertex30 && index < 3;
		case RegisterClass::AttributeOutput: return !pixel && stage != ShaderStage::Vertex30 && index < 2;
		case RegisterClass::TexcoordOutput: return !pixel && index < (stage == ShaderStage::Vertex30 ? 12u : 8u);
		case RegisterClass::ColorOutput: return pixel && index < 4;
		case RegisterClass::DepthOutput: return pixel && index == 0;
		default: return false;
	}
}

bool validDeclaration(uint32_t declaration, uint32_t token, ShaderStage stage)
{
	const auto index = registerIndex(token);
	if (!(declaration & 0x80000000u) || !(token & 0x000f0000u))
		return false;
	const auto semantic = (declaration & 0xfu) <= 13;
	if (!isPixel(stage))
		return semantic && ((registerClass(token) == RegisterClass::Input && index < 16) ||
			(stage == ShaderStage::Vertex30 && registerClass(token) == RegisterClass::TexcoordOutput && index < 12));
	switch (registerClass(token))
	{
		case RegisterClass::Input: return stage == ShaderStage::Pixel30 ? semantic && index < 10 : index < 2;
		case RegisterClass::Texture: return stage == ShaderStage::Pixel20 && index < 8;
		case RegisterClass::Sampler:
		{
			const unsigned type = (declaration >> 27) & 0xfu;
			return index < 16 && type >= 2 && type <= 4;
		}
		default: return false;
	}
}

bool validShaderInstruction(Words words, ShaderStage stage, size_t &length)
{
	const auto token = words.front();
	const auto opcode = token & 0xffffu;
	const bool legacy = stage == ShaderStage::Vertex11;
	const bool vertex = !isPixel(stage);
	const unsigned control = (token >> 16) & 0xffu;
	const size_t operands = opcode == 0x25 && stage == ShaderStage::Vertex30 ? 2 : shaderOperands(opcode);
	const size_t encoded = (token >> 24) & 0xfu;
	length = legacy ? operands : encoded;
	if (operands >= 16 || length < operands || length >= words.size() - 1 ||
		(legacy && encoded) || (token & 0xf0000000u) ||
		control > (opcode == 0x29 ? 6u : opcode == 0x42 ? 2u : 0u))
		return false;
	const auto direct = [](uint32_t word) { return (word & 0x80002000u) == 0x80000000u; };
	const auto scalarSource = [&](uint32_t word) {
		const auto swizzle = (word >> 16) & 0xffu;
		return direct(word) && validSource(word, stage) && swizzle == (swizzle & 3u) * 0x55u;
	};
	if (operands && !direct(words[opcode == 0x1f ? 2 : 1]))
		return false;
	switch (opcode)
	{
		case 0x00: return length == 0;
		case 0x1f: return length == operands && validDeclaration(words[1], words[2], stage);
		case 0x25:
		{
			if (length != operands || (stage != ShaderStage::Vertex20 && stage != ShaderStage::Vertex30) ||
				registerClass(words[1]) != RegisterClass::Temporary || !validDestination(words[1], stage) ||
				(words[1] & 0x000c0000u) || !scalarSource(words[2]))
				return false;
			if (stage == ShaderStage::Vertex30)
				return true;
			const auto polynomial = [&](uint32_t word) {
				return direct(word) && registerClass(word) == RegisterClass::Constant &&
					((word >> 16) & 0xfffu) == 0xe4u && validSource(word, stage);
			};
			return polynomial(words[3]) && polynomial(words[4]) &&
				registerIndex(words[3]) != registerIndex(words[4]);
		}
		case 0x26: return length == operands && stage == ShaderStage::Vertex20 &&
			registerClass(words[1]) == RegisterClass::Integer && registerIndex(words[1]) < 16 &&
			((words[1] >> 16) & 0xfffu) == 0xe4u;
		case 0x28: return length == operands && stage == ShaderStage::Vertex20 &&
			registerClass(words[1]) == RegisterClass::Boolean && registerIndex(words[1]) < 16;
		case 0x29: return length == operands && stage == ShaderStage::Vertex30 && control > 0 &&
			scalarSource(words[1]) && scalarSource(words[2]);
		case 0x27: return length == operands && stage == ShaderStage::Vertex20;
		case 0x2a: case 0x2b: return length == operands &&
			(stage == ShaderStage::Vertex20 || stage == ShaderStage::Vertex30);
		case 0x30: return length == operands && stage == ShaderStage::Vertex20 &&
			registerClass(words[1]) == RegisterClass::Integer && registerIndex(words[1]) < 16;
		case 0x42: return length == operands && !vertex && direct(words[2]) && direct(words[3]) &&
			registerClass(words[1]) == RegisterClass::Temporary && validDestination(words[1], stage) &&
			validSource(words[2], stage) && registerClass(words[3]) == RegisterClass::Sampler &&
			registerIndex(words[3]) < 16;
		case 0x51: return length == operands && registerClass(words[1]) == RegisterClass::Constant &&
			registerIndex(words[1]) < floatRegisterCount(stage);
	}
	const bool writesAddress = registerClass(words[1]) == RegisterClass::Texture && !registerIndex(words[1]) &&
		((words[1] >> 16) & 0xfu) == (legacy ? 1u : 8u);
	if ((opcode == 0x2e && (stage != ShaderStage::Vertex20 || !writesAddress)) ||
		(opcode != 0x2e && !(opcode == 1 && legacy && writesAddress) && !validDestination(words[1], stage)))
		return false;
	size_t cursor = 2;
	for (size_t i = 1; i < operands; ++i)
	{
		if (cursor > length || !(words[cursor] & 0x80000000u) || !validSource(words[cursor], stage))
			return false;
		const auto source = words[cursor++];
		if (source & 0x2000u)
		{
			if (!vertex || registerClass(source) != RegisterClass::Constant)
				return false;
			if (!legacy)
			{
				if (cursor > length)
					return false;
				const auto address = words[cursor++];
				if (!direct(address) || registerClass(address) != RegisterClass::Texture || registerIndex(address) ||
					((address >> 16) & 0xfffu) != 0xffu)
					return false;
			}
		}
	}
	return cursor == length + 1;
}

void collectFloatReads(Words operands, unsigned opcode, ShaderStage stage,
	std::array<bool, 256> &reads, std::array<bool, 256> &literals)
{
	if (opcode == 0x1f || opcode == 0x30 || operands.empty())
		return;
	if (opcode == 0x51)
	{
		literals[registerIndex(operands.front())] = true;
		return;
	}
	for (const auto operand : operands)
	{
		if (registerClass(operand) != RegisterClass::Constant)
			continue;
		if (operand & 0x2000u)
			std::fill_n(reads.begin(), floatRegisterCount(stage), true);
		else
			reads[registerIndex(operand)] = true;
	}
}

RegisterRange coveringRange(const std::array<bool, 256> &used)
{
	const auto first = std::find(used.begin(), used.end(), true);
	if (first == used.end())
		return {};
	const auto last = std::find(used.rbegin(), used.rend(), true).base();
	return {static_cast<unsigned>(first - used.begin()), static_cast<unsigned>(last - first)};
}

RegisterRange coveringRange(const std::vector<Binding> &bindings, unsigned bank)
{
	RegisterRange range;
	for (const auto &binding : bindings)
	{
		if (binding.bank != bank)
			continue;
		const unsigned end = std::max(range.first + range.count, binding.first + binding.count);
		range.first = range.count ? std::min(range.first, binding.first) : binding.first;
		range.count = end - range.first;
	}
	return range;
}

unsigned inputCount(unsigned operation)
{
	switch (operation)
	{
		case 0x100: case 0x101: case 0x103: case 0x104: case 0x107: case 0x108: case 0x109:
			return 1;
		case 0x200: case 0x201: case 0x202: case 0x203: case 0x204: case 0x205: case 0x500:
			return 2;
		case 0x300:
			return 3;
		default:
			return 0;
	}
}

bool readInstructions(Words words, Program &program, size_t &remaining)
{
	if (words.empty() || words[0] > 512)
		return false;
	const auto count = words.front();
	if (!spend(remaining, count * sizeof(Instruction)))
		return false;
	program.instructions.reserve(count);
	words = words.subspan(1);
	const bool firstBlock = program.instructions.empty();
	unsigned tempWords = firstBlock ? 0 : program.tempWords;
	for (unsigned i = 0; i < count; ++i)
	{
		if (words.size() < 2)
			return false;
		const unsigned operation = (words[0] >> 20) & 0x7ff;
		const unsigned components = words[0] & 0xffff;
		const auto inputs = inputCount(operation);
		if (!inputs || !components || components > 4 || words[1] != inputs || words.size() < 2 + 3 * (inputs + 1))
			return false;
		Instruction ins{operation, components, (words[0] >> 31) != 0, {}, {}};
		words = words.subspan(2);
		for (unsigned j = 0; j < inputs; ++j)
		{
			if (words[0] || (words[1] != 1 && words[1] != 2 && words[1] != 4 && words[1] != 7))
				return false;
			ins.inputs[j] = {words[1], words[2]};
			if (words[1] == 7)
			{
				const unsigned components = j == 0 && ins.scalar ? 1 : ins.components;
				tempWords = std::max<unsigned>(tempWords, words[2] + (components == 1 ? 1 : ins.components));
			}
			words = words.subspan(3);
		}
		if (words[0] || (words[1] != 4 && words[1] != 7))
			return false;
		ins.output = {words[1], words[2]};
		if (words[1] == 7)
			tempWords = std::max<unsigned>(tempWords, words[2] + (operation == 0x500 ? 1 : ins.components));
		words = words.subspan(3);
		program.instructions.push_back(ins);
	}
	program.tempWords = std::min<unsigned>(tempWords, 1024);
	return true;
}

bool readPreshader(Words words, Program &program, size_t &remaining, bool standalone = false)
{
	if (words.empty())
		return true;
	if ((words[0] & 0xffff0000u) != 0x46580000u)
		return false;
	words = words.subspan(1);
	bool constantsSeen = false, literalsSeen = false, expressionsSeen = false, infoSeen = false;
	while (!words.empty() && (words.front() & 0xffffu) == 0xfffeu)
	{
		const auto chunk = takeComment(words);
		if (chunk.empty())
			return false;
		switch (chunk.front())
		{
			case constantTable:
				if (constantsSeen || !readBindings(chunk.subspan(1), program.inputs, remaining))
					return false;
				constantsSeen = true;
				break;
			case literalTable:
				if (literalsSeen || chunk.size() < 2 || chunk[1] > (chunk.size() - 2) / 2 ||
					!spend(remaining, chunk[1] * sizeof(double)))
					return false;
				literalsSeen = true;
				program.literals.reserve(chunk[1]);
				for (size_t i = 0; i < chunk[1]; ++i)
					program.literals.push_back(std::bit_cast<double>(uint64_t(chunk[2 + i * 2]) | (uint64_t(chunk[3 + i * 2]) << 32)));
				break;
			case expressionList:
				if (expressionsSeen || !readInstructions(chunk.subspan(1), program, remaining))
					return false;
				expressionsSeen = true;
				break;
			case preshaderInfo:
				if (infoSeen)
					return false;
				infoSeen = true;
				break;
			default:
				return false;
		}
	}
	return !program.instructions.empty() && (!standalone || (words.size() == 1 && words.front() == 0x0000ffffu));
}

template<class SetBindingFn>
void applyBinding(const Binding &binding, const SetBindingFn &setBinding, Registers &registers)
{
	if (binding.bank == 3)
		return;
	if (binding.bank == 0)
	{
		auto values = std::span(registers.booleans).subspan(binding.first, binding.count);
		std::transform(binding.defaults.begin(), binding.defaults.end(), values.begin(),
			[](uint32_t value) { return value != 0; });
		setBinding(binding, {}, values);
	}
	else
	{
		auto values = std::span(registers.floats).subspan(binding.first, binding.count);
		for (size_t i = 0; i < binding.defaults.size(); ++i)
			values[i / 4][i % 4] = std::bit_cast<float>(binding.defaults[i]);
		setBinding(binding, values, {});
	}
}

template<class SetBindingFn>
void applyBindings(const std::vector<Binding> &bindings, const SetBindingFn &setBinding, Registers &registers)
{
	for (const auto &binding : bindings)
		applyBinding(binding, setBinding, registers);
}

double evaluate(unsigned operation, double a, double b, double c)
{
	switch (operation)
	{
		case 0x100: return a;
		case 0x101: return -a;
		case 0x103: return 1.0 / a;
		case 0x104: return a - std::floor(a);
		case 0x107: return 1.0 / std::sqrt(std::abs(a));
		case 0x108: return std::sin(a);
		case 0x109: return std::cos(a);
		case 0x200: return std::fmin(a, b);
		case 0x201: return std::fmax(a, b);
		case 0x202: return a < b ? 1.0 : 0.0;
		case 0x203: return a >= b ? 1.0 : 0.0;
		case 0x204: return a + b;
		case 0x205: return a * b;
		case 0x300: return a >= 0.0 ? b : c;
	}
	return 0.0;
}

}

std::optional<Program> readProgram(std::span<const uint8_t> bytes, bool vertex)
{
	size_t remaining = maxDecodedProgramBytes;
	if (bytes.size() < 8 || bytes.size() % 4 || !spend(remaining, bytes.size()))
		return std::nullopt;
	Program program;
	program.tokens.reserve(bytes.size() / 4);
	for (; !bytes.empty(); bytes = bytes.subspan(4))
		program.tokens.push_back(readWord(bytes));
	auto words = Words(program.tokens);
	const auto version = words.front();
	const bool legacy = vertex && version == 0xfffe0101u;
	const bool modelThree = version == (vertex ? 0xfffe0300u : 0xffff0300u);
	if (!legacy && !modelThree && version != (vertex ? 0xfffe0200u : 0xffff0200u))
		return std::nullopt;
	const auto stage = legacy ? ShaderStage::Vertex11 :
		vertex ? (modelThree ? ShaderStage::Vertex30 : ShaderStage::Vertex20) :
		(modelThree ? ShaderStage::Pixel30 : ShaderStage::Pixel20);
	words = words.subspan(1);
	bool constantsSeen = false, preshaderSeen = false;
	std::array<bool, 256> floatReads{};
	std::array<bool, 256> floatLiterals{};
	std::array<bool, 24> elseSeen{};
	std::array<unsigned, 16> repeatCount{};
	size_t nesting = 0;
	bool repeating = false;
	while (words.size() > 1)
	{
		const auto opcode = words.front() & 0xffffu;
		if (opcode == 0xfffeu)
		{
			const auto chunk = takeComment(words);
			if (chunk.empty())
				return std::nullopt;
			if (chunk.front() == constantTable)
			{
				if (constantsSeen || !readBindings(chunk.subspan(1), program.bindings, remaining, stage))
					return std::nullopt;
				constantsSeen = true;
			}
			if (chunk.front() == preshaderChunk)
			{
				if (preshaderSeen || !readPreshader(chunk.subspan(1), program, remaining))
					return std::nullopt;
				preshaderSeen = true;
			}
		}
		else
		{
			size_t operands;
			if (!validShaderInstruction(words, stage, operands))
				return std::nullopt;
			if (opcode == 0x30)
			{
				if (repeating || nesting)
					return std::nullopt;
				repeatCount[registerIndex(words[1])] = words[2];
			}
			else if (opcode == 0x26)
			{
				const auto count = repeatCount[registerIndex(words[1])];
				if (repeating || nesting || !count || count > 16)
					return std::nullopt;
				repeating = true;
			}
			else if (opcode == 0x27)
			{
				if (!repeating || nesting)
					return std::nullopt;
				repeating = false;
			}
			if (opcode == 0x28 || opcode == 0x29)
			{
				if (nesting == elseSeen.size())
					return std::nullopt;
				elseSeen[nesting++] = false;
			}
			else if (opcode == 0x2a)
			{
				if (!nesting || elseSeen[nesting - 1])
					return std::nullopt;
				elseSeen[nesting - 1] = true;
			}
			else if (opcode == 0x2b)
			{
				if (!nesting)
					return std::nullopt;
				--nesting;
			}
			collectFloatReads(words.subspan(1, operands), opcode, stage, floatReads, floatLiterals);
			words = words.subspan(1 + operands);
		}
	}
	if (words.size() != 1 || words.front() != 0x0000ffffu || !constantsSeen || nesting || repeating)
		return std::nullopt;
	for (size_t i = 0; i < floatReads.size(); ++i)
		floatReads[i] = floatReads[i] && !floatLiterals[i];
	program.floatReads = coveringRange(floatReads);
	program.booleanReads = coveringRange(program.bindings, 0);
	program.hashes = RetailShader::tokenHashes(program.tokens);
	return program;
}

std::optional<Program> readStateProgram(std::span<const uint8_t> bytes)
{
	size_t remaining = maxDecodedProgramBytes;
	if (bytes.size() < 8 || bytes.size() % 4 || !spend(remaining, bytes.size()) ||
		readWord(bytes) != 0x46580200u || readWord(bytes.last(4)) != 0x0000ffffu)
		return {};
	std::vector<uint32_t> words;
	words.reserve(bytes.size() / 4);
	for (; !bytes.empty(); bytes = bytes.subspan(4))
		words.push_back(readWord(bytes));
	Program program;
	if (!readPreshader(words, program, remaining, true))
		return {};
	return program;
}

namespace
{
unsigned outputComponents(const Instruction &instruction)
{
	return instruction.operation == 0x500 ? 1 : instruction.components;
}

bool validInstruction(const Program &program, const Instruction &ins)
{
	for (unsigned j = 0; j < inputCount(ins.operation); ++j)
	{
		const auto [bank, offset] = ins.inputs[j];
		const unsigned components = j == 0 && ins.scalar ? 1 : ins.components;
		const auto size = bank == 1 ? program.literals.size() : 1024;
		if (offset >= size || components > size - offset)
			return false;
	}
	return ins.output.offset < 1024 && outputComponents(ins) <= 1024 - ins.output.offset;
}

bool evaluateInstruction(const Program &program, const Instruction &ins, const Registers &inputs,
	const Registers &registers, const std::array<float, 1024> &temps, Register &result)
{
	const auto count = inputCount(ins.operation);
	const auto dot = ins.operation == 0x500;
	std::array<std::array<double, 4>, 3> inputsByComponent{};
	std::array<double, 4> values{};
	for (unsigned j = 0; j < count; ++j)
	{
		const auto [bank, offset] = ins.inputs[j];
		const unsigned components = j == 0 && ins.scalar ? 1 : ins.components;
		for (unsigned c = 0; c < ins.components; ++c)
		{
			const unsigned index = offset + (components == 1 ? 0 : c);
			inputsByComponent[j][c] = bank == 1 ? program.literals[index] :
				bank == 2 ? inputs.floats[index / 4][index % 4] :
				bank == 4 ? registers.floats[index / 4][index % 4] : temps[index];
		}
	}
	for (unsigned c = 0; c < ins.components; ++c)
	{
		if (dot)
			values[0] += inputsByComponent[0][c] * inputsByComponent[1][c];
		else
			values[c] = evaluate(ins.operation, inputsByComponent[0][c], inputsByComponent[1][c], inputsByComponent[2][c]);
	}
	for (unsigned c = 0; c < outputComponents(ins); ++c)
	{
		result[c] = static_cast<float>(values[c]);
		if (!std::isfinite(result[c]))
			return false;
	}
	return true;
}

void storeInstruction(const Instruction &ins, const Register &result, Registers &registers, std::array<float, 1024> &temps)
{
	const auto [bank, offset] = ins.output;
	for (unsigned c = 0; c < outputComponents(ins); ++c)
	{
		const unsigned i = offset + c;
		(bank == 4 ? registers.floats[i / 4][i % 4] : temps[i]) = result[c];
	}
}

bool runPreshader(const Program &program, const Registers &inputs, Registers &registers)
{
	if (program.instructions.empty())
		return true;
	std::array<float, 1024> temps;
	std::fill_n(temps.begin(), std::min<std::size_t>(program.tempWords, temps.size()), 0.0f);
	for (const auto &ins : program.instructions)
	{
		Register result;
		if (!validInstruction(program, ins) || !evaluateInstruction(program, ins, inputs, registers, temps, result))
			return false;
		storeInstruction(ins, result, registers, temps);
	}
	return true;
}

}

bool fillRegisters(const Program &program, const SetBinding &setBinding, Registers &registers)
{
	Registers inputs;
	applyBindings(program.bindings, setBinding, registers);
	applyBindings(program.inputs, setBinding, inputs);
	return runPreshader(program, inputs, registers);
}

namespace
{
constexpr std::pair<std::string_view, ParamId> parameterNames[] = {
	{"World", ParamId::World},
	{"View", ParamId::View},
	{"Projection", ParamId::Projection},
	{"ViewI", ParamId::ViewI},
	{"Shroud", ParamId::Shroud},
	{"ShadowInfo", ParamId::ShadowInfo},
	{"Fog", ParamId::Fog},
	{"DirectionalLight", ParamId::DirectionalLight},
	{"PointLight", ParamId::PointLight},
	{"AmbientLightColor", ParamId::AmbientLightColor},
	{"DiffuseColor", ParamId::DiffuseColor},
	{"ColorAmbient", ParamId::ColorAmbient},
	{"ColorDiffuse", ParamId::ColorDiffuse},
	{"ColorSpecular", ParamId::ColorSpecular},
	{"ColorEmissive", ParamId::ColorEmissive},
	{"Shininess", ParamId::Shininess},
	{"Opacity", ParamId::Opacity},
	{"OpacityOverride", ParamId::OpacityOverride},
	{"HouseColorEnable", ParamId::HouseColorEnable},
	{"Cloud", ParamId::Cloud},
};

bool instancedParam(ParamId id)
{
	switch (id)
	{
	case ParamId::World:
	case ParamId::DirectionalLight:
	case ParamId::PointLight:
	case ParamId::AmbientLightColor:
	case ParamId::ColorAmbient:
	case ParamId::ColorDiffuse:
	case ParamId::ColorSpecular:
	case ParamId::ColorEmissive:
	case ParamId::Shininess:
	case ParamId::Opacity:
	case ParamId::OpacityOverride:
		return true;
	default:
		return false;
	}
}

template<std::size_t Count>
void copyRegisters(std::span<Register> values, const std::array<Register, Count> &source)
{
	std::copy_n(source.begin(), std::min(values.size(), source.size()), values.begin());
}

void writeMaterialProperty(std::string_view name, const W3dFx::Material *material, std::span<Register> values)
{
	if (!material)
		return;
	const auto property = material->properties.find(name);
	if (property == material->properties.end())
		return;
	if (const auto *scalar = std::get_if<float>(&property->second))
		values[0][0] = *scalar;
	else if (const auto *four = std::get_if<W3dFx::Float4>(&property->second))
		values[0] = *four;
	else if (const auto *three = std::get_if<W3dFx::Float3>(&property->second))
		std::copy(three->begin(), three->end(), values[0].begin());
}

void writeParameter(ParamId id, const Binding &binding, const MeshEffectParams &params, std::span<Register> values)
{
	if (values.empty())
		return;
	switch (id)
	{
	case ParamId::World: copyRegisters(values, params.world); return;
	case ParamId::View: copyRegisters(values, params.view); return;
	case ParamId::Projection: copyRegisters(values, params.projection); return;
	case ParamId::ViewI: copyRegisters(values, params.inverseView); return;
	case ParamId::Shroud: values[0] = params.shroud; return;
	case ParamId::ShadowInfo:
		if (!params.useShadows)
			break;
		copyRegisters(values, params.worldToShadow);
		if (values.size() > 4)
			values[4] = {0.0f, 0.0f, params.shadowTexel, params.shadowTexel};
		return;
	case ParamId::Fog: copyRegisters(values, params.fog); return;
	case ParamId::DirectionalLight: copyRegisters(values, params.directional); return;
	case ParamId::PointLight: copyRegisters(values, params.point); return;
	case ParamId::AmbientLightColor: values[0] = params.ambientLight; return;
	case ParamId::DiffuseColor: values[0] = params.diffuseColor; return;
	case ParamId::ColorAmbient: values[0] = params.colorAmbient; return;
	case ParamId::ColorDiffuse: values[0] = params.colorDiffuse; return;
	case ParamId::ColorSpecular: values[0] = params.colorSpecular; return;
	case ParamId::ColorEmissive: values[0] = params.colorEmissive; return;
	case ParamId::Shininess:
		if (!params.hasShininess)
			break;
		values[0][0] = params.shininess;
		return;
	case ParamId::Opacity: values[0][0] = params.opacity; return;
	case ParamId::OpacityOverride: values[0][0] = params.opacityOverride; return;
	case ParamId::HouseColorEnable: values[0][0] = 0.0f; return;
	case ParamId::Cloud: values[0] = params.cloud; return;
	case ParamId::Unbound: break;
	}
	writeMaterialProperty(binding.name, params.material, values);
}

void applyPlan(const std::vector<Binding> &bindings, const std::vector<ParamId> &ids, const MeshEffectParams &params,
	Registers &registers)
{
	applyBindings(bindings, [&](const Binding &binding, std::span<Register> values, std::span<int>) {
		writeParameter(ids[static_cast<std::size_t>(&binding - bindings.data())], binding, params, values);
	}, registers);
}
}

ParamId paramIdFor(std::string_view name)
{
	const auto found = std::find_if(std::begin(parameterNames), std::end(parameterNames),
		[name](const auto &entry) { return entry.first == name; });
	return found == std::end(parameterNames) ? ParamId::Unbound : found->second;
}

void writeBinding(const Binding &binding, const MeshEffectParams &params, std::span<Register> values)
{
	writeParameter(paramIdFor(binding.name), binding, params, values);
}

namespace
{
unsigned bindingExtent(const std::vector<Binding> &bindings)
{
	unsigned extent = 0;
	for (const Binding &binding : bindings)
		if (binding.bank != 0 && binding.bank != 3)
			extent = std::max(extent, binding.first + binding.count);
	return std::min<unsigned>(extent, 256);
}
}

ParamPlan planFor(const Program &program)
{
	ParamPlan plan;
	for (const Binding &binding : program.bindings)
		plan.bindings.push_back(paramIdFor(binding.name));
	for (const Binding &binding : program.inputs)
		plan.inputs.push_back(paramIdFor(binding.name));
	plan.registerExtent = bindingExtent(program.bindings);
	plan.inputExtent = bindingExtent(program.inputs);
	for (const Instruction &instruction : program.instructions)
	{
		const auto [bank, offset] = instruction.output;
		if (bank != 4)
			continue;
		const unsigned components = instruction.operation == 0x500 ? 1 : instruction.components;
		plan.registerExtent = std::max(plan.registerExtent, std::min<unsigned>((offset + components + 3) / 4, 256));
	}
	return plan;
}

std::bitset<256> instancedRegisters(const Program &program, const ParamPlan &plan)
{
	std::bitset<256> result;
	for (std::size_t i = 0; i < program.bindings.size() && i < plan.bindings.size(); ++i)
	{
		const Binding &binding = program.bindings[i];
		if (binding.bank == 2 && instancedParam(plan.bindings[i]))
			for (unsigned reg = binding.first; reg < binding.first + binding.count && reg < result.size(); ++reg)
				result.set(reg);
	}
	for (const Instruction &instruction : program.instructions)
	{
		const auto [bank, offset] = instruction.output;
		if (bank != 4)
			continue;
		const unsigned components = instruction.operation == 0x500 ? 1 : instruction.components;
		for (unsigned component = 0; component < components && (offset + component) / 4 < result.size(); ++component)
			result.set((offset + component) / 4);
	}
	return result;
}

bool fillRegisters(const Program &program, const ParamPlan &plan, const MeshEffectParams &params, Registers &registers)
{
	if (plan.bindings.size() != program.bindings.size() || plan.inputs.size() != program.inputs.size())
		return false;
	static thread_local Registers inputs;
	const ClearedRegisters cleared(inputs, plan.inputExtent);
	applyPlan(program.bindings, plan.bindings, params, registers);
	applyPlan(program.inputs, plan.inputs, params, inputs);
	return runPreshader(program, inputs, registers);
}

std::optional<RegisterRecipe> RegisterRecipe::Build(const Program &program, const ParamPlan &plan, const MeshEffectParams &shared)
{
	std::optional<RegisterRecipe> recipe(std::in_place);
	if (!recipe->Reset(program, plan, shared))
		recipe.reset();
	return recipe;
}

bool RegisterRecipe::Reset(const Program &source, const ParamPlan &plan, const MeshEffectParams &shared)
{
	if (plan.bindings.size() != source.bindings.size() || plan.inputs.size() != source.inputs.size())
		return false;
	program = &source;
	registerExtent = plan.registerExtent;
	inputExtent = plan.inputExtent;
	dynamicInputExtent = 0;
	dynamicTempExtent = 0;
	readsBank4 = false;
	memberInstructions = 0;
	base = {};
	inputs = {};
	memberRegisters.reset();
	memberBindings.clear();
	memberInputs.clear();
	sharedBindings.clear();
	sharedInputs.clear();
	instructions.clear();
	packInstructions.clear();
	sharedEvals.clear();
	sharedInputRegs.clear();
	const auto prepareBindings = [&](const std::vector<Binding> &bindings, const std::vector<ParamId> &parameters,
		Registers &base, std::vector<BindingEntry> &member, std::vector<BindingEntry> &sharedList, std::bitset<1024> &memberWords) {
		std::bitset<256> covered, varying;
		for (std::size_t i = 0; i < bindings.size(); ++i)
		{
			const auto &binding = bindings[i];
			if (binding.bank == 0 || binding.bank == 3)
				continue;
			const bool dynamic = instancedParam(parameters[i]);
			for (unsigned r = binding.first; r < binding.first + binding.count; ++r)
			{
				if (covered[r] && (dynamic || varying[r]))
					return false;
				covered.set(r);
				varying.set(r, dynamic);
			}
		}
		for (std::size_t i = 0; i < bindings.size(); ++i)
		{
			const auto &binding = bindings[i];
			const auto parameter = parameters[i];
			if (binding.bank != 0 && binding.bank != 3 && instancedParam(parameter))
			{
				member.push_back({&binding, parameter});
				for (unsigned word = 4 * binding.first; word < 4 * (binding.first + binding.count); ++word)
					memberWords.set(word);
			}
			else
			{
				sharedList.push_back({&binding, parameter});
				applyBinding(binding, [&](const Binding &entry, std::span<Register> values, std::span<int>) {
					writeParameter(parameter, entry, shared, values);
				}, base);
			}
		}
		return true;
	};

	std::bitset<1024> memberInputWords, memberOutputs, memberTemps;
	if (!prepareBindings(source.bindings, plan.bindings, base, memberBindings, sharedBindings, memberOutputs) ||
		!prepareBindings(source.inputs, plan.inputs, inputs, memberInputs, sharedInputs, memberInputWords))
		return false;

	Registers sharedOutputs = base;
	const auto boundMemberOutputs = memberOutputs;
	bool overwritesMemberBinding = false;
	std::array<float, 1024> temps{};
	for (const auto &ins : source.instructions)
	{
		if (!validInstruction(source, ins))
			return false;
		bool dynamic = false;
		for (unsigned j = 0; j < inputCount(ins.operation); ++j)
		{
			const auto [bank, offset] = ins.inputs[j];
			if (bank == 1)
				continue;
			const auto &words = bank == 2 ? memberInputWords : bank == 4 ? memberOutputs : memberTemps;
			const unsigned first = offset;
			const unsigned end = first + (j == 0 && ins.scalar ? 1 : ins.components);
			if (bank == 2)
				inputExtent = std::max(inputExtent, (end + 3) / 4);
			if (bank == 4)
				registerExtent = std::max(registerExtent, (end + 3) / 4);
			for (unsigned word = first; word < end; ++word)
				dynamic |= words[word];
		}
		auto &words = ins.output.bank == 4 ? memberOutputs : memberTemps;
		for (unsigned c = 0; c < outputComponents(ins); ++c)
		{
			const auto offset = ins.output.offset + c;
			words.set(offset, dynamic);
			if (ins.output.bank == 4 && boundMemberOutputs[offset])
				overwritesMemberBinding = true;
		}
		if (dynamic)
		{
			for (unsigned j = 0; j < inputCount(ins.operation); ++j)
			{
				const auto [bank, offset] = ins.inputs[j];
				const unsigned end = offset + (j == 0 && ins.scalar ? 1 : ins.components);
				if (bank == 2)
					dynamicInputExtent = std::max(dynamicInputExtent, (end + 3) / 4);
				else if (bank == 4)
					readsBank4 = true;
			}
			instructions.push_back({&ins, std::nullopt});
			++memberInstructions;
		}
		else
		{
			Register result{};
			if (!evaluateInstruction(source, ins, inputs, sharedOutputs, temps, result))
				return false;
			storeInstruction(ins, result, sharedOutputs, temps);
			instructions.push_back({&ins, result});
		}
	}
	for (unsigned word = 0; word < memberOutputs.size(); ++word)
		if (memberOutputs[word])
			memberRegisters.set(word / 4);
	if (!memberInstructions && !overwritesMemberBinding)
	{
		for (const auto &entry : instructions)
		{
			std::uint8_t foldMask = 0;
			if (entry.instruction->output.bank == 4)
			{
				const auto offset = entry.instruction->output.offset;
				for (unsigned c = 0; c < outputComponents(*entry.instruction); ++c)
				{
					base.floats[(offset + c) / 4][(offset + c) % 4] = (*entry.shared)[c];
					foldMask |= static_cast<std::uint8_t>(1u << c);
				}
			}
			sharedEvals.push_back({entry.instruction, -1, -1, foldMask});
		}
		instructions.clear();
	}
	else
	{
		std::bitset<1024> dynamicWrittenBank4;
		std::bitset<256> dynamicReadInputs;
		for (const auto &entry : instructions)
		{
			if (entry.shared)
				continue;
			const auto &ins = *entry.instruction;
			if (ins.output.bank == 4)
			{
				for (unsigned c = 0; c < outputComponents(ins); ++c)
					dynamicWrittenBank4.set(ins.output.offset + c);
			}
			for (unsigned j = 0; j < inputCount(ins.operation); ++j)
			{
				const auto [bank, offset] = ins.inputs[j];
				if (bank != 2)
					continue;
				const unsigned end = offset + (j == 0 && ins.scalar ? 1 : ins.components);
				for (unsigned reg = offset / 4; reg < (end + 3) / 4; ++reg)
					dynamicReadInputs.set(reg);
			}
		}
		for (unsigned reg = 0; reg < dynamicReadInputs.size(); ++reg)
			if (dynamicReadInputs[reg])
				sharedInputRegs.push_back(reg);

		std::vector<std::int32_t> revPackIndex(instructions.size(), -1);
		std::vector<std::uint8_t> foldMasks(instructions.size(), 0);
		std::bitset<1024> liveTemps;
		std::bitset<1024> writtenBase;
		for (std::size_t rev = instructions.size(); rev-- > 0;)
		{
			const auto &entry = instructions[rev];
			const auto &ins = *entry.instruction;
			if (!entry.shared)
			{
				packInstructions.push_back(entry);
				if (ins.output.bank == 5)
				{
					const unsigned end = ins.output.offset + outputComponents(ins);
					dynamicTempExtent = std::max(dynamicTempExtent, end);
					for (unsigned c = 0; c < outputComponents(ins); ++c)
						liveTemps.reset(ins.output.offset + c);
				}
				for (unsigned j = 0; j < inputCount(ins.operation); ++j)
				{
					const auto [bank, offset] = ins.inputs[j];
					if (bank != 5)
						continue;
					const unsigned end = offset + (j == 0 && ins.scalar ? 1 : ins.components);
					dynamicTempExtent = std::max(dynamicTempExtent, end);
					for (unsigned word = offset; word < end; ++word)
						liveTemps.set(word);
				}
			}
			else if (ins.output.bank == 5)
			{
				bool needed = false;
				for (unsigned c = 0; c < outputComponents(ins); ++c)
					needed |= liveTemps[ins.output.offset + c];
				if (needed)
				{
					revPackIndex[rev] = static_cast<std::int32_t>(packInstructions.size());
					packInstructions.push_back(entry);
					dynamicTempExtent = std::max(dynamicTempExtent, ins.output.offset + outputComponents(ins));
					for (unsigned c = 0; c < outputComponents(ins); ++c)
						liveTemps.reset(ins.output.offset + c);
				}
			}
			else if (ins.output.bank == 4)
			{
				bool clobbered = false;
				for (unsigned c = 0; c < outputComponents(ins); ++c)
					clobbered |= boundMemberOutputs[ins.output.offset + c] || dynamicWrittenBank4[ins.output.offset + c];
				if (clobbered)
				{
					revPackIndex[rev] = static_cast<std::int32_t>(packInstructions.size());
					packInstructions.push_back(entry);
				}
				else
				{
					const auto offset = ins.output.offset;
					for (unsigned c = 0; c < outputComponents(ins); ++c)
					{
						const unsigned word = offset + c;
						if (!writtenBase[word])
						{
							base.floats[word / 4][word % 4] = (*entry.shared)[c];
							writtenBase.set(word);
							foldMasks[rev] |= static_cast<std::uint8_t>(1u << c);
						}
					}
				}
			}
		}
		std::reverse(packInstructions.begin(), packInstructions.end());
		const std::int32_t packCount = static_cast<std::int32_t>(packInstructions.size());
		for (std::size_t i = 0; i < instructions.size(); ++i)
		{
			if (!instructions[i].shared)
				continue;
			const std::int32_t packIndex = revPackIndex[i] >= 0 ? packCount - 1 - revPackIndex[i] : -1;
			sharedEvals.push_back({instructions[i].instruction, static_cast<std::int32_t>(i), packIndex, foldMasks[i]});
		}
	}
	return true;
}

bool RegisterRecipe::Update_Shared(const MeshEffectParams &shared)
{
	if (!program)
		return false;
	std::fill_n(base.floats.begin(), registerExtent, Register{});
	base.booleans = {};
	std::fill_n(inputs.floats.begin(), inputExtent, Register{});
	inputs.booleans = {};
	const auto apply = [&](const std::vector<BindingEntry> &bindings, Registers &target) {
		for (const auto &entry : bindings)
			applyBinding(*entry.binding, [&](const Binding &binding, std::span<Register> values, std::span<int>) {
				writeParameter(entry.parameter, binding, shared, values);
			}, target);
	};
	apply(sharedBindings, base);
	apply(sharedInputs, inputs);
	if (!sharedEvals.empty())
	{
		static thread_local Registers sharedOutputs;
		std::copy_n(base.floats.begin(), registerExtent, sharedOutputs.floats.begin());
		sharedOutputs.booleans = base.booleans;
		std::array<float, 1024> temps{};
		for (const auto &eval : sharedEvals)
		{
			Register result{};
			if (!evaluateInstruction(*program, *eval.instruction, inputs, sharedOutputs, temps, result))
				return false;
			storeInstruction(*eval.instruction, result, sharedOutputs, temps);
			if (eval.instructionIndex >= 0)
				instructions[eval.instructionIndex].shared = result;
			if (eval.packIndex >= 0)
				packInstructions[eval.packIndex].shared = result;
			if (eval.foldMask)
			{
				const auto offset = eval.instruction->output.offset;
				for (unsigned c = 0; c < outputComponents(*eval.instruction); ++c)
					if (eval.foldMask & (1u << c))
						base.floats[(offset + c) / 4][(offset + c) % 4] = result[c];
			}
		}
	}
	return true;
}

Registers RegisterRecipe::Shared_Registers() const
{
	Registers registers = base;
	for (const auto &entry : instructions)
	{
		const auto &ins = *entry.instruction;
		if (entry.shared && ins.output.bank == 4)
			for (unsigned c = 0; c < outputComponents(ins); ++c)
			{
				const unsigned word = ins.output.offset + c;
				registers.floats[word / 4][word % 4] = (*entry.shared)[c];
			}
	}
	return registers;
}

bool RegisterRecipe::Pack(const MeshEffectParams &member, Registers &registers) const
{
	const auto apply = [&](const std::vector<BindingEntry> &bindings, Registers &target) {
		for (const auto &entry : bindings)
			applyBinding(*entry.binding, [&](const Binding &binding, std::span<Register> values, std::span<int>) {
				writeParameter(entry.parameter, binding, member, values);
			}, target);
	};
	std::copy_n(base.floats.begin(), registerExtent, registers.floats.begin());
	registers.booleans = base.booleans;
	apply(memberBindings, registers);
	if (instructions.empty())
		return true;

	static thread_local Registers memberValues;
	std::copy_n(inputs.floats.begin(), inputExtent, memberValues.floats.begin());
	apply(memberInputs, memberValues);
	std::array<float, 1024> temps;
	std::fill_n(temps.begin(), std::min<std::size_t>(program->tempWords, temps.size()), 0.0f);
	for (const auto &entry : instructions)
	{
		const auto &ins = *entry.instruction;
		if (entry.shared)
			storeInstruction(ins, *entry.shared, registers, temps);
		else
		{
			Register result;
			if (!evaluateInstruction(*program, ins, memberValues, registers, temps, result))
				return false;
			storeInstruction(ins, result, registers, temps);
		}
	}
	return true;
}

bool RegisterRecipe::PackSlots(const MeshEffectParams &member, std::span<const unsigned> slots,
	std::vector<float> &record) const
{
	if (slots.empty())
	{
		record.clear();
		return true;
	}
	struct PackScratch
	{
		Registers registers;
		Registers memberValues;
		std::array<float, 1024> temps;
	};
	static thread_local PackScratch scratch;
	const auto apply = [&](const std::vector<BindingEntry> &bindings, Registers &target) {
		for (const auto &entry : bindings)
			applyBinding(*entry.binding, [&](const Binding &binding, std::span<Register> values, std::span<int>) {
				writeParameter(entry.parameter, binding, member, values);
			}, target);
	};
	if (packInstructions.empty())
	{
		for (const unsigned reg : slots)
			scratch.registers.floats[reg] = base.floats[reg];
		apply(memberBindings, scratch.registers);
	}
	else
	{
		if (readsBank4)
			std::copy_n(base.floats.begin(), registerExtent, scratch.registers.floats.begin());
		else
			for (const unsigned reg : slots)
				scratch.registers.floats[reg] = base.floats[reg];
		apply(memberBindings, scratch.registers);
		for (const unsigned reg : sharedInputRegs)
			scratch.memberValues.floats[reg] = inputs.floats[reg];
		apply(memberInputs, scratch.memberValues);
		const std::size_t tempCount = std::min<std::size_t>(dynamicTempExtent, scratch.temps.size());
		if (tempCount > 0)
			std::fill_n(scratch.temps.begin(), tempCount, 0.0f);
		for (const auto &entry : packInstructions)
		{
			const auto &ins = *entry.instruction;
			if (entry.shared)
				storeInstruction(ins, *entry.shared, scratch.registers, scratch.temps);
			else
			{
				Register result;
				if (!evaluateInstruction(*program, ins, scratch.memberValues, scratch.registers, scratch.temps, result))
					return false;
				storeInstruction(ins, result, scratch.registers, scratch.temps);
			}
		}
	}
	record.resize(slots.size() * 4);
	float *out = record.data();
	for (const unsigned reg : slots)
	{
		const auto &value = scratch.registers.floats[reg];
		std::memcpy(out, value.data(), sizeof(value));
		out += 4;
	}
	return true;
}

}
