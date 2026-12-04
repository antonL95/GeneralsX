#include "RetailShader/Bytecode.h"

#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace RetailShader
{
namespace
{

constexpr uint32_t endToken = 0x0000ffffu;
constexpr uint32_t commentOpcode = 0xfffeu;
constexpr uint32_t relativeBit = 0x2000u;
constexpr uint32_t coissueBit = 0x40000000u;
constexpr uint32_t predicateBit = 0x10000000u;

uint32_t registerType(uint32_t token)
{
	return ((token >> 28) & 7u) | ((token >> 8) & 0x18u);
}

size_t legacyOperandCount(uint32_t opcode, bool pixel, uint32_t major, uint32_t minor)
{
	switch (opcode)
	{
		case OpNop: case OpEndRep: case OpElse: case OpEndIf: case OpBreak: case OpRet: case OpEndLoop: case OpPhase:
			return 0;
		case OpRep: case OpIf: case OpTexkill: case OpTexdepth: case OpCall: case OpLabel: case OpBreakp:
			return 1;
		case OpTexcoord:
			return pixel && major == 1 && minor == 4 ? 2 : 1;
		case OpTex:
			if (pixel && major == 1)
				return minor == 4 ? 2 : 1;
			return 3;
		case OpMov: case OpRcp: case OpRsq: case OpExp: case OpLog: case OpLit: case OpFrc: case OpAbs:
		case OpNrm: case OpMova: case OpExpp: case OpLogp: case OpTexbem: case OpTexbeml: case OpTexreg2ar:
		case OpTexreg2gb: case OpTexm3x2pad: case OpTexm3x2tex: case OpTexm3x3pad: case OpTexm3x3tex:
		case OpTexm3x3vspec: case OpTexreg2rgb: case OpTexdp3tex: case OpTexm3x2depth: case OpTexdp3:
		case OpTexm3x3: case OpIfc: case OpBreakc: case OpCallnz: case OpLoop: case OpDcl: case OpDefb:
		case OpDsx: case OpDsy:
			return 2;
		case OpAdd: case OpSub: case OpMul: case OpDp3: case OpDp4: case OpMin: case OpMax: case OpSlt:
		case OpSge: case OpDst: case OpM4x4: case OpM4x3: case OpM3x4: case OpM3x3: case OpM3x2: case OpPow:
		case OpCrs: case OpTexm3x3spec: case OpBem: case OpTexldl: case OpSetp:
			return 3;
		case OpMad: case OpLrp: case OpSgn: case OpCnd: case OpCmp: case OpDp2Add:
			return 4;
		case OpTexldd:
			return 5;
		case OpSinCos:
			return pixel || major >= 3 ? 2 : 4;
		case OpDef: case OpDefi:
			return 5;
	}
	throw std::runtime_error("unknown opcode " + std::to_string(opcode));
}

bool hasDestination(uint32_t opcode)
{
	switch (opcode)
	{
		case OpNop: case OpRep: case OpEndRep: case OpIf: case OpIfc: case OpElse: case OpEndIf: case OpBreak:
		case OpBreakc: case OpBreakp: case OpCall: case OpCallnz: case OpLoop: case OpRet: case OpEndLoop:
		case OpLabel: case OpPhase:
			return false;
	}
	return true;
}

class Reader
{
public:
	explicit Reader(std::span<const uint32_t> tokens) : m_tokens(tokens) {}

	uint32_t next()
	{
		if (m_cursor >= m_tokens.size())
			throw std::runtime_error("truncated shader");
		return m_tokens[m_cursor++];
	}

	size_t cursor() const { return m_cursor; }

	void skip(size_t count)
	{
		if (count > m_tokens.size() - m_cursor)
			throw std::runtime_error("truncated comment");
		m_cursor += count;
	}

private:
	std::span<const uint32_t> m_tokens;
	size_t m_cursor = 0;
};

Destination readDestination(uint32_t token)
{
	Destination destination;
	destination.type = registerType(token);
	destination.index = token & 0x7ffu;
	destination.mask = (token >> 16) & 0xfu;
	const uint32_t modifier = (token >> 20) & 0xfu;
	destination.saturate = modifier & 1u;
	destination.partial = modifier & 2u;
	destination.centroid = modifier & 4u;
	const uint32_t shift = (token >> 24) & 0xfu;
	destination.shift = shift & 8u ? static_cast<int>(shift) - 16 : static_cast<int>(shift);
	if (token & relativeBit)
		throw std::runtime_error("relative destination");
	return destination;
}

Source readSource(Reader &reader, uint32_t token, const Shader &shader)
{
	Source source;
	source.type = registerType(token);
	source.index = token & 0x7ffu;
	const uint32_t swizzle = (token >> 16) & 0xffu;
	for (unsigned i = 0; i < 4; ++i)
		source.swizzle[i] = static_cast<uint8_t>((swizzle >> (i * 2)) & 3u);
	source.modifier = (token >> 24) & 0xfu;
	source.relative = token & relativeBit;
	if (source.relative)
	{
		if (shader.major >= 2)
		{
			const uint32_t address = reader.next();
			source.relativeType = registerType(address);
			source.relativeIndex = address & 0x7ffu;
			source.relativeComponent = (address >> 16) & 3u;
		}
		else if (shader.pixel)
			throw std::runtime_error("relative source in a pixel shader");
	}
	return source;
}

}

std::optional<Shader> decode(std::span<const uint32_t> tokens, std::string &error)
{
	try
	{
		Reader reader(tokens);
		const uint32_t version = reader.next();
		Shader shader;
		const uint32_t kind = version >> 16;
		if (kind != 0xfffe && kind != 0xffff)
			throw std::runtime_error("not a shader");
		shader.pixel = kind == 0xffff;
		shader.major = (version >> 8) & 0xffu;
		shader.minor = version & 0xffu;
		if (shader.major < 1 || shader.major > 3)
			throw std::runtime_error("unsupported shader model " + std::to_string(shader.major));
		while (true)
		{
			const uint32_t token = reader.next();
			if (token == endToken)
				break;
			const uint32_t opcode = token & 0xffffu;
			if (opcode == commentOpcode)
			{
				reader.skip((token >> 16) & 0x7fffu);
				continue;
			}
			Instruction instruction;
			instruction.opcode = opcode;
			instruction.control = (token >> 16) & 0xffu;
			instruction.coissue = shader.pixel && shader.major == 1 && (token & coissueBit);
			instruction.predicated = token & predicateBit;
			const size_t start = reader.cursor();
			const size_t expected = legacyOperandCount(opcode, shader.pixel, shader.major, shader.minor);
			const size_t length = shader.major >= 2 ? ((token >> 24) & 0xfu) : expected;
			if (opcode == OpDcl)
			{
				const uint32_t declaration = reader.next();
				instruction.usage = declaration & 0x1fu;
				instruction.usageIndex = (declaration >> 16) & 0xfu;
				instruction.samplerType = (declaration >> 27) & 0xfu;
				instruction.hasDestination = true;
				instruction.destination = readDestination(reader.next());
			}
			else if (opcode == OpDef || opcode == OpDefi || opcode == OpDefb)
			{
				instruction.hasDestination = true;
				instruction.destination = readDestination(reader.next());
				const size_t count = opcode == OpDefb ? 1 : 4;
				for (size_t i = 0; i < count; ++i)
					instruction.literal[i] = reader.next();
			}
			else
			{
				if (hasDestination(opcode) && length)
				{
					instruction.hasDestination = true;
					instruction.destination = readDestination(reader.next());
				}
				while (reader.cursor() - start < length)
				{
					const uint32_t operand = reader.next();
					if (instruction.predicated && registerType(operand) == RegPredicate &&
						instruction.sources.empty() && reader.cursor() - start == (instruction.hasDestination ? 2u : 1u))
					{
						instruction.predicateNot = ((operand >> 24) & 0xfu) == ModNot;
						const uint32_t swizzle = (operand >> 16) & 0xffu;
						for (unsigned i = 0; i < 4; ++i)
							instruction.predicateSwizzle[i] = static_cast<uint8_t>((swizzle >> (i * 2)) & 3u);
						continue;
					}
					instruction.sources.push_back(readSource(reader, operand, shader));
				}
			}
			if (reader.cursor() - start != length)
				throw std::runtime_error("instruction length mismatch at opcode " + std::string(opcodeName(opcode)));
			shader.code.push_back(std::move(instruction));
		}
		return shader;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

std::vector<uint32_t> tokensFromBytes(std::span<const uint8_t> bytes)
{
	std::vector<uint32_t> tokens(bytes.size() / 4);
	if (!tokens.empty())
		std::memcpy(tokens.data(), bytes.data(), tokens.size() * 4);
	return tokens;
}

uint64_t bytecodeHash(std::span<const uint32_t> tokens)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	for (const uint32_t token : tokens)
		for (unsigned i = 0; i < 4; ++i)
		{
			hash ^= (token >> (i * 8)) & 0xffu;
			hash *= 0x100000001b3ull;
		}
	return hash;
}

const char *opcodeName(uint32_t opcode)
{
	switch (opcode)
	{
		case OpNop: return "nop";
		case OpMov: return "mov";
		case OpAdd: return "add";
		case OpSub: return "sub";
		case OpMad: return "mad";
		case OpMul: return "mul";
		case OpRcp: return "rcp";
		case OpRsq: return "rsq";
		case OpDp3: return "dp3";
		case OpDp4: return "dp4";
		case OpMin: return "min";
		case OpMax: return "max";
		case OpSlt: return "slt";
		case OpSge: return "sge";
		case OpExp: return "exp";
		case OpLog: return "log";
		case OpLit: return "lit";
		case OpDst: return "dst";
		case OpLrp: return "lrp";
		case OpFrc: return "frc";
		case OpM4x4: return "m4x4";
		case OpM4x3: return "m4x3";
		case OpM3x4: return "m3x4";
		case OpM3x3: return "m3x3";
		case OpM3x2: return "m3x2";
		case OpCall: return "call";
		case OpCallnz: return "callnz";
		case OpLoop: return "loop";
		case OpRet: return "ret";
		case OpEndLoop: return "endloop";
		case OpLabel: return "label";
		case OpDcl: return "dcl";
		case OpPow: return "pow";
		case OpCrs: return "crs";
		case OpSgn: return "sgn";
		case OpAbs: return "abs";
		case OpNrm: return "nrm";
		case OpSinCos: return "sincos";
		case OpRep: return "rep";
		case OpEndRep: return "endrep";
		case OpIf: return "if";
		case OpIfc: return "ifc";
		case OpElse: return "else";
		case OpEndIf: return "endif";
		case OpBreak: return "break";
		case OpBreakc: return "breakc";
		case OpMova: return "mova";
		case OpDefb: return "defb";
		case OpDefi: return "defi";
		case OpTexcoord: return "texcoord";
		case OpTexkill: return "texkill";
		case OpTex: return "tex";
		case OpTexbem: return "texbem";
		case OpTexbeml: return "texbeml";
		case OpTexreg2ar: return "texreg2ar";
		case OpTexreg2gb: return "texreg2gb";
		case OpTexm3x2pad: return "texm3x2pad";
		case OpTexm3x2tex: return "texm3x2tex";
		case OpTexm3x3pad: return "texm3x3pad";
		case OpTexm3x3tex: return "texm3x3tex";
		case OpTexm3x3spec: return "texm3x3spec";
		case OpTexm3x3vspec: return "texm3x3vspec";
		case OpExpp: return "expp";
		case OpLogp: return "logp";
		case OpCnd: return "cnd";
		case OpDef: return "def";
		case OpTexreg2rgb: return "texreg2rgb";
		case OpTexdp3tex: return "texdp3tex";
		case OpTexm3x2depth: return "texm3x2depth";
		case OpTexdp3: return "texdp3";
		case OpTexm3x3: return "texm3x3";
		case OpTexdepth: return "texdepth";
		case OpCmp: return "cmp";
		case OpBem: return "bem";
		case OpDp2Add: return "dp2add";
		case OpDsx: return "dsx";
		case OpDsy: return "dsy";
		case OpTexldd: return "texldd";
		case OpSetp: return "setp";
		case OpTexldl: return "texldl";
		case OpBreakp: return "breakp";
		case OpPhase: return "phase";
	}
	return "unknown";
}

namespace
{

std::string registerName(uint32_t type, uint32_t index, const Shader &shader)
{
	const char *prefix = "?";
	switch (type)
	{
		case RegTemp: prefix = "r"; break;
		case RegInput: prefix = "v"; break;
		case RegConst: prefix = "c"; break;
		case 3: prefix = shader.pixel ? "t" : "a"; break;
		case RegRasterOut: return index == 0 ? "oPos" : index == 1 ? "oFog" : "oPts";
		case RegAttrOut: prefix = "oD"; break;
		case 6: prefix = shader.major >= 3 ? "o" : "oT"; break;
		case RegConstInt: prefix = "i"; break;
		case RegColorOut: prefix = "oC"; break;
		case RegDepthOut: return "oDepth";
		case RegSampler: prefix = "s"; break;
		case RegConstBool: prefix = "b"; break;
		case RegLoop: return "aL";
		case RegMisc: return index ? "vFace" : "vPos";
		case RegLabel: prefix = "l"; break;
		case RegPredicate: prefix = "p"; break;
	}
	return prefix + std::to_string(index);
}

std::string modifierPrefix(uint32_t modifier)
{
	switch (modifier)
	{
		case ModNeg: case ModBiasNeg: case ModSignNeg: case ModX2Neg: return "-";
		case ModComp: return "1-";
		case ModAbs: return "abs(";
		case ModAbsNeg: return "-abs(";
		case ModNot: return "!";
	}
	return {};
}

std::string modifierSuffix(uint32_t modifier)
{
	switch (modifier)
	{
		case ModBias: case ModBiasNeg: return "_bias";
		case ModSign: case ModSignNeg: return "_bx2";
		case ModX2: case ModX2Neg: return "_x2";
		case ModDz: return "_dz";
		case ModDw: return "_dw";
		case ModAbs: case ModAbsNeg: return ")";
	}
	return {};
}

}

std::string disassemble(const Shader &shader)
{
	std::string text = std::string(shader.pixel ? "ps_" : "vs_") + std::to_string(shader.major) + "_" +
		std::to_string(shader.minor) + "\n";
	const char components[] = "xyzw";
	for (const auto &instruction : shader.code)
	{
		if (instruction.coissue)
			text += "+";
		if (instruction.predicated)
		{
			text += instruction.predicateNot ? "(!p0." : "(p0.";
			for (const auto component : instruction.predicateSwizzle)
				text += components[component];
			text += ") ";
		}
		text += opcodeName(instruction.opcode);
		if (instruction.opcode == OpDcl)
			text += "_" + std::to_string(instruction.usage) + "_" + std::to_string(instruction.usageIndex) +
				(instruction.samplerType ? "_tex" + std::to_string(instruction.samplerType) : "");
		if (instruction.destination.saturate)
			text += "_sat";
		if (instruction.destination.shift)
			text += "_shift" + std::to_string(instruction.destination.shift);
		if (instruction.control)
			text += "_c" + std::to_string(instruction.control);
		if (instruction.hasDestination)
		{
			text += " " + registerName(instruction.destination.type, instruction.destination.index, shader);
			if (instruction.destination.mask != 0xf)
			{
				text += ".";
				for (unsigned i = 0; i < 4; ++i)
					if (instruction.destination.mask & (1u << i))
						text += components[i];
			}
		}
		if (instruction.opcode == OpDef)
		{
			char buffer[96];
			std::snprintf(buffer, sizeof(buffer), ", %g, %g, %g, %g",
				std::bit_cast<float>(instruction.literal[0]), std::bit_cast<float>(instruction.literal[1]),
				std::bit_cast<float>(instruction.literal[2]), std::bit_cast<float>(instruction.literal[3]));
			text += buffer;
		}
		else if (instruction.opcode == OpDefi)
		{
			for (unsigned i = 0; i < 4; ++i)
				text += ", " + std::to_string(static_cast<int32_t>(instruction.literal[i]));
		}
		else if (instruction.opcode == OpDefb)
			text += instruction.literal[0] ? ", true" : ", false";
		for (const auto &source : instruction.sources)
		{
			text += instruction.hasDestination || &source != &instruction.sources.front() ? ", " : " ";
			text += modifierPrefix(source.modifier) + registerName(source.type, source.index, shader);
			if (source.relative)
				text += "[" + registerName(source.relativeType, source.relativeIndex, shader) + "." +
					components[source.relativeComponent] + "]";
			if (source.swizzle != std::array<uint8_t, 4>{0, 1, 2, 3})
			{
				text += ".";
				for (unsigned i = 0; i < 4; ++i)
					text += components[source.swizzle[i]];
			}
			text += modifierSuffix(source.modifier);
		}
		text += "\n";
	}
	return text;
}

}
