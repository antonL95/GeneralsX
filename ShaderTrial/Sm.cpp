#include "Sm.h"

#include <bit>
#include <cstdio>
#include <stdexcept>

namespace ShaderTrial
{
namespace
{

uint32_t registerType(uint32_t token)
{
	return ((token >> 28) & 7u) | ((token >> 8) & 0x18u);
}

size_t legacyOperandCount(uint32_t opcode, bool pixel, uint32_t major)
{
	switch (opcode)
	{
		case OpNop: case OpEndRep: case OpElse: case OpEndIf: case OpBreak: case 0x1c: case 0x1d: case OpPhase:
			return 0;
		case OpRep: case OpIf: case OpTexcoord: case OpTexkill: case 0x57: case 0x19: case 0x1e:
			return 1;
		case OpTex:
			return pixel && major < 2 ? 1 : 3;
		case OpMov: case OpRcp: case OpRsq: case OpExp: case OpLog: case OpLit: case OpFrc: case OpAbs:
		case OpNrm: case OpMova: case OpExpp: case OpLogp: case 0x43: case 0x44: case 0x45: case 0x46:
		case 0x47: case 0x48: case 0x49: case 0x4a: case 0x4d: case 0x52: case 0x53: case 0x54: case 0x55:
		case 0x56: case OpIfc: case OpBreakc: case 0x1a: case 0x1b: case OpDcl: case OpDefb:
			return 2;
		case OpAdd: case OpSub: case OpMul: case OpDp3: case OpDp4: case OpMin: case OpMax: case OpSlt:
		case OpSge: case OpDst: case OpM4x4: case OpM4x3: case OpM3x4: case OpM3x3: case OpM3x2: case OpPow:
		case OpCrs: case 0x4c: case 0x59:
			return 3;
		case OpMad: case OpLrp: case OpSgn: case OpCnd: case OpCmp: case OpDp2Add:
			return 4;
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
		case OpNop: case OpRep: case OpEndRep: case OpIf: case OpIfc: case OpElse: case OpEndIf:
		case OpBreak: case OpBreakc: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e: case OpPhase:
			return false;
	}
	return true;
}

class Decoder
{
public:
	Decoder(std::span<const uint32_t> tokens) : m_tokens(tokens) {}

	uint32_t next()
	{
		if (m_cursor >= m_tokens.size())
			throw std::runtime_error("truncated shader");
		return m_tokens[m_cursor++];
	}

	bool atEnd() const { return m_cursor >= m_tokens.size(); }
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
	const uint32_t shift = (token >> 24) & 0xfu;
	destination.shift = shift & 8u ? static_cast<int>(shift) - 16 : static_cast<int>(shift);
	if (token & 0x2000u)
		throw std::runtime_error("relative destination");
	return destination;
}

Source readSource(Decoder &decoder, uint32_t token, uint32_t major, bool pixel)
{
	Source source;
	source.type = registerType(token);
	source.index = token & 0x7ffu;
	const uint32_t swizzle = (token >> 16) & 0xffu;
	for (unsigned i = 0; i < 4; ++i)
		source.swizzle[i] = static_cast<uint8_t>((swizzle >> (i * 2)) & 3u);
	source.modifier = (token >> 24) & 0xfu;
	source.relative = token & 0x2000u;
	if (source.relative)
	{
		if (major >= 2)
		{
			const uint32_t address = decoder.next();
			source.relativeType = registerType(address);
			source.relativeIndex = address & 0x7ffu;
			source.relativeComponent = (address >> 16) & 3u;
		}
		else if (pixel)
			throw std::runtime_error("relative source in a pixel shader");
	}
	return source;
}

}

std::optional<Shader> decode(std::span<const uint32_t> tokens, std::string &error)
{
	try
	{
		Decoder decoder(tokens);
		const uint32_t version = decoder.next();
		Shader shader;
		const uint32_t kind = version >> 16;
		if (kind != 0xfffe && kind != 0xffff)
			throw std::runtime_error("not a shader");
		shader.pixel = kind == 0xffff;
		shader.major = (version >> 8) & 0xffu;
		shader.minor = version & 0xffu;
		while (true)
		{
			const uint32_t token = decoder.next();
			if (token == 0x0000ffffu)
				break;
			const uint32_t opcode = token & 0xffffu;
			if (opcode == 0xfffe)
			{
				decoder.skip((token >> 16) & 0x7fffu);
				continue;
			}
			Instruction instruction;
			instruction.opcode = opcode;
			instruction.control = (token >> 16) & 0xffu;
			instruction.predicated = token & 0x10000000u;
			const size_t start = decoder.cursor();
			const size_t length = shader.major >= 2 ? ((token >> 24) & 0xfu) :
				legacyOperandCount(opcode, shader.pixel, shader.major);
			if (shader.major >= 2)
				legacyOperandCount(opcode, shader.pixel, shader.major);
			if (opcode == OpDcl)
			{
				const uint32_t declaration = decoder.next();
				instruction.usage = declaration & 0x1fu;
				instruction.usageIndex = (declaration >> 16) & 0xfu;
				instruction.samplerType = (declaration >> 27) & 0xfu;
				instruction.hasDestination = true;
				instruction.destination = readDestination(decoder.next());
			}
			else if (opcode == OpDef || opcode == OpDefi || opcode == OpDefb)
			{
				instruction.hasDestination = true;
				instruction.destination = readDestination(decoder.next());
				const size_t count = opcode == OpDefb ? 1 : 4;
				for (size_t i = 0; i < count; ++i)
					instruction.literal[i] = decoder.next();
			}
			else
			{
				if (hasDestination(opcode) && length)
				{
					instruction.hasDestination = true;
					instruction.destination = readDestination(decoder.next());
				}
				while (decoder.cursor() - start < length)
				{
					const uint32_t operand = decoder.next();
					if (instruction.predicated && instruction.sources.empty() && registerType(operand) == RegPredicate)
						continue;
					instruction.sources.push_back(readSource(decoder, operand, shader.major, shader.pixel));
				}
			}
			if (decoder.cursor() - start != length)
				throw std::runtime_error("instruction length mismatch at opcode " + std::to_string(opcode));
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
		case 0x43: return "texbem";
		case 0x44: return "texbeml";
		case 0x45: return "texreg2ar";
		case 0x46: return "texreg2gb";
		case 0x47: return "texm3x2pad";
		case 0x48: return "texm3x2tex";
		case 0x49: return "texm3x3pad";
		case 0x4a: return "texm3x3tex";
		case 0x4c: return "texm3x3spec";
		case 0x4d: return "texm3x3vspec";
		case OpExpp: return "expp";
		case OpLogp: return "logp";
		case OpCnd: return "cnd";
		case OpDef: return "def";
		case 0x52: return "texreg2rgb";
		case 0x53: return "texdp3tex";
		case 0x54: return "texm3x2depth";
		case 0x55: return "texdp3";
		case 0x56: return "texm3x3";
		case 0x57: return "texdepth";
		case OpCmp: return "cmp";
		case 0x59: return "bem";
		case OpDp2Add: return "dp2add";
		case OpPhase: return "phase";
		case 0x19: return "call";
		case 0x1a: return "callnz";
		case 0x1b: return "loop";
		case 0x1c: return "ret";
		case 0x1d: return "endloop";
		case 0x1e: return "label";
	}
	return "unknown";
}

namespace
{

std::string registerName(uint32_t type, uint32_t index, bool pixel)
{
	const char *prefix = "?";
	switch (type)
	{
		case RegTemp: prefix = "r"; break;
		case RegInput: prefix = "v"; break;
		case RegConst: prefix = "c"; break;
		case 3: prefix = pixel ? "t" : "a"; break;
		case RegRasterOut: return index == 0 ? "oPos" : index == 1 ? "oFog" : "oPts";
		case RegAttrOut: prefix = "oD"; break;
		case RegTexcoordOut: prefix = "oT"; break;
		case RegConstInt: prefix = "i"; break;
		case RegColorOut: prefix = "oC"; break;
		case RegDepthOut: return "oDepth";
		case RegSampler: prefix = "s"; break;
		case RegConstBool: prefix = "b"; break;
		case RegLoop: return "aL";
		case RegMisc: return index ? "vFace" : "vPos";
		case RegPredicate: prefix = "p"; break;
	}
	return prefix + std::to_string(index);
}

}

std::string disassemble(const Shader &shader)
{
	std::string text = std::string(shader.pixel ? "ps_" : "vs_") + std::to_string(shader.major) + "_" +
		std::to_string(shader.minor) + "\n";
	const char components[] = "xyzw";
	for (const auto &instruction : shader.code)
	{
		text += opcodeName(instruction.opcode);
		if (instruction.opcode == OpDcl)
			text += "_" + std::to_string(instruction.usage) + "_" + std::to_string(instruction.usageIndex) +
				(instruction.samplerType ? "_tex" + std::to_string(instruction.samplerType) : "");
		if (instruction.destination.saturate)
			text += "_sat";
		if (instruction.control)
			text += "_c" + std::to_string(instruction.control);
		if (instruction.hasDestination)
		{
			text += " " + registerName(instruction.destination.type, instruction.destination.index, shader.pixel);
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
		for (const auto &source : instruction.sources)
		{
			text += instruction.hasDestination || &source != &instruction.sources.front() ? ", " : " ";
			if (source.modifier == 1)
				text += "-";
			if (source.modifier == 11 || source.modifier == 12)
				text += source.modifier == 12 ? "-abs(" : "abs(";
			text += registerName(source.type, source.index, shader.pixel);
			if (source.relative)
			{
				text += "["+ registerName(source.relativeType, source.relativeIndex, shader.pixel) + "." +
					components[source.relativeComponent] + "]";
			}
			if (source.swizzle != std::array<uint8_t, 4>{0, 1, 2, 3})
			{
				text += ".";
				for (unsigned i = 0; i < 4; ++i)
					text += components[source.swizzle[i]];
			}
			if (source.modifier == 11 || source.modifier == 12)
				text += ")";
			else if (source.modifier > 1)
				text += "_m" + std::to_string(source.modifier);
		}
		text += "\n";
	}
	return text;
}

}
