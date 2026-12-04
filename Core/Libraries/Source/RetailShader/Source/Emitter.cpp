#include "RetailShader/Translator.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

namespace RetailShader
{
namespace
{

const char *componentNames = "xyzw";

std::string text(uint32_t value)
{
	return std::to_string(value);
}

std::string floatBits(uint32_t value)
{
	char buffer[40];
	std::snprintf(buffer, sizeof(buffer), "BITS(0x%08xu)", value);
	return buffer;
}

std::string literal4(const std::array<uint32_t, 4> &values)
{
	return "float4(" + floatBits(values[0]) + ", " + floatBits(values[1]) + ", " + floatBits(values[2]) + ", " +
		floatBits(values[3]) + ")";
}

std::string intLiteral4(const std::array<uint32_t, 4> &values)
{
	std::string result = "int4(";
	for (unsigned i = 0; i < 4; ++i)
		result += std::to_string(static_cast<int32_t>(values[i])) + (i < 3 ? ", " : ")");
	return result;
}

std::string maskText(uint32_t mask)
{
	std::string result;
	for (unsigned i = 0; i < 4; ++i)
		if (mask & (1u << i))
			result += componentNames[i];
	return result;
}

TextureKind kindFromDeclaration(uint32_t samplerType)
{
	switch (samplerType)
	{
		case 2: return TextureKind::Texture2D;
		case 3: return TextureKind::Cube;
		case 4: return TextureKind::Volume;
	}
	throw std::runtime_error("unsupported sampler type " + text(samplerType));
}

uint32_t d3d8InputUsage(uint32_t reg, uint32_t &index)
{
	static const uint32_t usages[] = {UsagePosition, UsageBlendWeight, UsageBlendIndices, UsageNormal, UsagePointSize,
		UsageColor, UsageColor};
	index = 0;
	if (reg < 5)
		return usages[reg];
	if (reg < 7)
	{
		index = reg - 5;
		return UsageColor;
	}
	index = reg - 7;
	return UsageTexcoord;
}

}

uint32_t varyingLocation(uint32_t usage, uint32_t index)
{
	switch (usage)
	{
		case UsageTexcoord:
			if (index < 8)
				return varyingTexcoord + index;
			break;
		case UsageColor:
			if (index < 2)
				return varyingColor + index;
			break;
		case UsageFog:
			if (index == 0)
				return varyingFog;
			break;
		case UsagePosition:
			if (index >= 1 && index <= 2)
				return varyingOther + index - 1;
			break;
		case UsageNormal:
			if (index < 2)
				return varyingOther + 2 + index;
			break;
		case UsageTangent:
			if (index < 2)
				return varyingOther + 4 + index;
			break;
		case UsageBinormal:
			if (index < 2)
				return varyingOther + 6 + index;
			break;
		case UsageBlendWeight:
			if (index == 0)
				return varyingOther + 8;
			break;
		case UsageBlendIndices:
			if (index == 0)
				return varyingOther + 9;
			break;
		case UsageDepth:
			if (index == 0)
				return varyingOther + 10;
			break;
		case UsagePointSize:
			if (index == 0)
				return varyingOther + 11;
			break;
	}
	throw std::runtime_error("no varying location for usage " + text(usage) + " index " + text(index));
}

namespace
{

struct VaryingSlot
{
	uint32_t usage;
	uint32_t index;
};

class Emitter
{
public:
	Emitter(const Shader &shader, const Options &options) : m_shader(shader), m_options(options), m_msl(options.language == Language::Msl)
	{
	}

	Translation run()
	{
		collect();
		std::string body;
		for (size_t i = 0; i < m_shader.code.size(); ++i)
		{
			const auto &instruction = m_shader.code[i];
			if (i + 1 < m_shader.code.size() && m_shader.code[i + 1].coissue)
			{
				body += coissuePair(instruction, m_shader.code[i + 1]);
				++i;
				continue;
			}
			body += statement(instruction);
		}
		if (m_depth != 0)
			throw std::runtime_error("unbalanced flow control");
		Translation translation;
		translation.text = prelude() + (m_shader.pixel ? pixelEntry(body) : vertexEntry(body));
		translation.entry = m_msl ? "retail_main" : "main";
		translation.interface = m_interface;
		return translation;
	}

private:
	bool legacyPixel() const { return m_shader.pixel && m_shader.major == 1; }
	bool legacyTextureRegisters() const { return legacyPixel() && m_shader.minor < 4; }

	void collect()
	{
		m_interface.pixel = m_shader.pixel;
		m_interface.major = m_shader.major;
		m_interface.minor = m_shader.minor;
		for (const auto &instruction : m_shader.code)
		{
			switch (instruction.opcode)
			{
				case OpDef: m_floatDefs[instruction.destination.index] = instruction.literal; break;
				case OpDefi: m_intDefs[instruction.destination.index] = instruction.literal; break;
				case OpDefb: m_boolDefs[instruction.destination.index] = instruction.literal[0] != 0; break;
				case OpDcl: declare(instruction); break;
				case OpCall: case OpCallnz: case OpLabel: case OpRet:
					throw std::runtime_error("subroutines are not supported");
				default: break;
			}
			if (instruction.hasDestination && instruction.opcode != OpDcl && instruction.opcode != OpDef &&
				instruction.opcode != OpDefi && instruction.opcode != OpDefb)
				noteDestination(instruction);
			for (const auto &source : instruction.sources)
				noteSource(source);
			if (legacyPixel())
				noteLegacyTexture(instruction);
			if (m_shader.pixel && m_shader.major >= 2 && (instruction.opcode == OpTex || instruction.opcode == OpTexldl ||
				instruction.opcode == OpTexldd))
				if (instruction.sources.size() >= 2 && !m_samplers.count(instruction.sources[1].index))
					throw std::runtime_error("texture sampled through an undeclared sampler");
		}
		if (legacyPixel())
			m_temps = std::max(m_temps, 1u);
		for (const auto &[slot, kind] : m_samplers)
			m_interface.textures.push_back({slot, kind, !m_shader.pixel});
		for (const auto &[reg, slot] : m_inputs)
			m_interface.inputs.push_back({reg, slot.usage, slot.index, m_shader.major >= 2 || m_declaredInputs});
		for (const auto &[location, slot] : m_varyings)
			m_interface.varyings.push_back({location, slot.usage, slot.index});
	}

	void declare(const Instruction &instruction)
	{
		const auto &destination = instruction.destination;
		if (destination.type == RegSampler)
		{
			m_samplers[destination.index] = kindFromDeclaration(instruction.samplerType);
			return;
		}
		if (!m_shader.pixel)
		{
			if (destination.type == RegInput)
			{
				m_inputs[destination.index] = {instruction.usage, instruction.usageIndex};
				m_declaredInputs = true;
			}
			else if (destination.type == RegOutput && m_shader.major >= 3)
				m_outputs[destination.index] = {instruction.usage, instruction.usageIndex};
			return;
		}
		if (destination.type == RegInput)
		{
			if (m_shader.major >= 3)
				m_pixelInputs[destination.index] = {instruction.usage, instruction.usageIndex};
			else
				m_pixelInputs[destination.index] = {UsageColor, destination.index};
		}
		else if (destination.type == RegTexture)
			m_pixelTexcoords.insert(destination.index);
		else if (destination.type == RegMisc)
			m_misc.insert(destination.index);
	}

	void noteDestination(const Instruction &instruction)
	{
		const auto &destination = instruction.destination;
		if (destination.type == RegTemp)
			m_temps = std::max(m_temps, destination.index + 1);
		if (destination.type == RegColorOut)
		{
			if (destination.index > 3)
				throw std::runtime_error("colour output out of range");
			m_colorOutputs.insert(destination.index);
		}
		if (destination.type == RegDepthOut)
			m_interface.writesDepth = true;
		if (destination.type == RegPredicate)
			m_predicate = true;
		if (destination.type == RegAddress && !m_shader.pixel)
			m_address = true;
		if (!m_shader.pixel && m_shader.major < 3)
		{
			if (destination.type == RegTexcoordOut)
				m_varyings[varyingTexcoord + destination.index] = {UsageTexcoord, destination.index};
			else if (destination.type == RegAttrOut)
				m_varyings[varyingColor + destination.index] = {UsageColor, destination.index};
			else if (destination.type == RegRasterOut && destination.index == 1)
				m_varyings[varyingFog] = {UsageFog, 0};
		}
		if (legacyTextureRegisters() && destination.type == RegTexture)
			m_textureRegisters.insert(destination.index);
	}

	void noteSource(const Source &source)
	{
		switch (source.type)
		{
			case RegTemp: m_temps = std::max(m_temps, source.index + 1); break;
			case RegConst:
				m_interface.floatConstantsUsed = std::max(m_interface.floatConstantsUsed, source.index + 1);
				if (source.relative)
				{
					m_interface.relativeConstants = true;
					m_interface.floatConstantsUsed = floatConstantCount;
				}
				break;
			case RegConstInt: m_interface.intConstantsUsed = std::max(m_interface.intConstantsUsed, source.index + 1); break;
			case RegConstBool: m_interface.boolConstantsUsed = std::max(m_interface.boolConstantsUsed, source.index + 1); break;
			case RegInput:
				if (!m_shader.pixel && !m_inputs.count(source.index))
				{
					if (m_shader.major >= 2)
						throw std::runtime_error("vertex input read without declaration");
					uint32_t index = 0;
					const uint32_t usage = d3d8InputUsage(source.index, index);
					m_inputs[source.index] = {usage, index};
				}
				if (m_shader.pixel && m_shader.major < 3)
					m_pixelInputs[source.index] = {UsageColor, source.index};
				break;
			case RegTexture:
				if (m_shader.pixel && !legacyTextureRegisters())
					m_pixelTexcoords.insert(source.index);
				break;
			case RegMisc:
				if (m_shader.pixel)
					m_misc.insert(source.index);
				break;
			case RegPredicate: m_predicate = true; break;
		}
		if (source.relative && source.relativeType == RegAddress && !m_shader.pixel)
			m_address = true;
	}

	void noteLegacyTexture(const Instruction &instruction)
	{
		switch (instruction.opcode)
		{
			case OpTex:
				if (m_shader.minor < 4)
				{
					addLegacySampler(instruction.destination.index);
					m_legacyCoordinates.insert(instruction.destination.index);
				}
				else
				{
					addLegacySampler(instruction.destination.index);
					if (instruction.sources.at(0).type == RegTexture)
						m_pixelTexcoords.insert(instruction.sources[0].index);
				}
				break;
			case OpTexcoord:
				if (m_shader.minor < 4)
					m_legacyCoordinates.insert(instruction.destination.index);
				else if (instruction.sources.at(0).type == RegTexture)
					m_pixelTexcoords.insert(instruction.sources[0].index);
				break;
			case OpTexbem: case OpTexbeml:
				addLegacySampler(instruction.destination.index);
				m_legacyCoordinates.insert(instruction.destination.index);
				m_interface.usesBumpMatrices = true;
				break;
			case OpBem:
				m_interface.usesBumpMatrices = true;
				break;
			case OpTexkill:
				if (m_shader.minor < 4)
					m_legacyCoordinates.insert(instruction.destination.index);
				break;
			case OpTexreg2ar: case OpTexreg2gb: case OpTexreg2rgb: case OpTexm3x2pad: case OpTexm3x2tex:
			case OpTexm3x3pad: case OpTexm3x3tex: case OpTexm3x3spec: case OpTexm3x3vspec: case OpTexdp3tex:
			case OpTexm3x2depth: case OpTexdp3: case OpTexm3x3: case OpTexdepth: case OpPhase:
				throw std::runtime_error(std::string("unsupported legacy texture instruction ") + opcodeName(instruction.opcode));
			default:
				break;
		}
	}

	void addLegacySampler(uint32_t slot)
	{
		if (slot >= textureSlotCount)
			throw std::runtime_error("texture stage out of range");
		m_samplers[slot] = m_options.textureKinds[slot];
	}

	std::string prelude() const
	{
		std::string result;
		if (m_msl)
			result = "#include <metal_stdlib>\nusing namespace metal;\n"
				"#define BITS(x) as_type<float>(x)\n"
				"#define DISCARD discard_fragment()\n"
				"#define CONSTANTS constant Constants &U\n"
				"#define PASS_CONSTANTS U\n"
				"#define dfdx_ dfdx\n#define dfdy_ dfdy\n"
				"#define float4_cast(x) float4(x)\n"
				"struct Constants { float4 c[256]; int4 i[16]; int4 b[4]; float4 position; float4 alphaTest;"
				" float4 fogColor; float4 fog; float4 bumpMatrix[8]; float4 bumpLuminance[8]; };\n";
		else
			result = std::string("#version 450\n"
				"#define float4 vec4\n#define float3 vec3\n#define float2 vec2\n#define int4 ivec4\n#define bool4 bvec4\n"
				"#define rsqrt inversesqrt\n#define saturate(x) clamp(x, 0.0, 1.0)\n#define fract_ fract\n"
				"#define BITS(x) uintBitsToFloat(x)\n#define DISCARD discard\n"
				"#define CONSTANTS int unusedConstants\n#define PASS_CONSTANTS 0\n"
				"#define dfdx_ dFdx\n#define dfdy_ dFdy\n#define float4_cast(x) vec4(x)\n"
				"layout(std140, set = 0, binding = ") + text(m_shader.pixel ? glslPixelConstantBinding : glslVertexConstantBinding) +
				") uniform Constants { vec4 c[256]; ivec4 i[16]; ivec4 b[4]; vec4 position; vec4 alphaTest;"
				" vec4 fogColor; vec4 fog; vec4 bumpMatrix[8]; vec4 bumpLuminance[8]; } U;\n";
		result +=
			"float d_mul1(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }\n"
			"float4 d_mul(float4 a, float4 b) { return float4(d_mul1(a.x, b.x), d_mul1(a.y, b.y), d_mul1(a.z, b.z),"
			" d_mul1(a.w, b.w)); }\n"
			"float d_dp3(float4 a, float4 b) { return d_mul1(a.x, b.x) + d_mul1(a.y, b.y) + d_mul1(a.z, b.z); }\n"
			"float d_dp4(float4 a, float4 b) { return d_dp3(a, b) + d_mul1(a.w, b.w); }\n"
			"float d_rcp(float x) { return x == 1.0 ? 1.0 : 1.0 / x; }\n"
			"float d_rsq(float x) { float a = abs(x); return a == 1.0 ? 1.0 : rsqrt(a); }\n"
			"float d_log(float x) { return log2(abs(x)); }\n"
			"float d_pow(float a, float b) { return exp2(b * log2(abs(a))); }\n"
			"float4 d_lit(float4 s) { float4 r = float4(1.0, 0.0, 0.0, 1.0);"
			" float p = clamp(s.w, -127.9961, 127.9961);"
			" if (s.x > 0.0) { r.y = s.x; if (s.y > 0.0) r.z = exp2(p * log2(s.y)); } return r; }\n"
			"float4 d_dst(float4 a, float4 b) { return float4(1.0, a.y * b.y, a.z, b.w); }\n"
			"float4 d_nrm(float4 v) { float d = d_dp3(v, v); if (d == 0.0) return float4(0.0); return v * rsqrt(d); }\n"
			"float4 d_slt(float4 a, float4 b) { return float4(a.x < b.x ? 1.0 : 0.0, a.y < b.y ? 1.0 : 0.0,"
			" a.z < b.z ? 1.0 : 0.0, a.w < b.w ? 1.0 : 0.0); }\n"
			"float4 d_sge(float4 a, float4 b) { return float4(a.x >= b.x ? 1.0 : 0.0, a.y >= b.y ? 1.0 : 0.0,"
			" a.z >= b.z ? 1.0 : 0.0, a.w >= b.w ? 1.0 : 0.0); }\n"
			"float4 d_cmp(float4 a, float4 b, float4 c) { return float4(a.x >= 0.0 ? b.x : c.x, a.y >= 0.0 ? b.y : c.y,"
			" a.z >= 0.0 ? b.z : c.z, a.w >= 0.0 ? b.w : c.w); }\n"
			"float4 d_cnd(float4 a, float4 b, float4 c) { return float4(a.x > 0.5 ? b.x : c.x, a.y > 0.5 ? b.y : c.y,"
			" a.z > 0.5 ? b.z : c.z, a.w > 0.5 ? b.w : c.w); }\n"
			"float4 d_sgn(float4 a) { return float4(a.x > 0.0 ? 1.0 : (a.x < 0.0 ? -1.0 : 0.0),"
			" a.y > 0.0 ? 1.0 : (a.y < 0.0 ? -1.0 : 0.0), a.z > 0.0 ? 1.0 : (a.z < 0.0 ? -1.0 : 0.0),"
			" a.w > 0.0 ? 1.0 : (a.w < 0.0 ? -1.0 : 0.0)); }\n"
			"float4 d_frc(float4 x) { return x - floor(x); }\n"
			"float4 d_crs(float4 a, float4 b) { return float4(cross(a.xyz, b.xyz), 0.0); }\n"
			"float4 d_expp1(float x) { float f = floor(x); return float4(exp2(f), x - f, exp2(x), 1.0); }\n"
			"int4 d_address(float4 x) { return int4(floor(x + 0.5)); }\n"
			"int4 d_address_floor(float4 x) { return int4(floor(x)); }\n"
			"bool d_compare(float a, float b, int op) { if (op == 1) return a > b; if (op == 2) return a == b;"
			" if (op == 3) return a >= b; if (op == 4) return a < b; if (op == 5) return a != b; return a <= b; }\n";
		if (m_interface.relativeConstants)
		{
			result += "float4 crel(CONSTANTS, int i)\n{\n\tif (i < 0 || i > 255) return float4(0.0);\n";
			for (const auto &[index, values] : m_floatDefs)
				result += "\tif (i == " + text(index) + ") return " + literal4(values) + ";\n";
			result += "\treturn U.c[i];\n}\n";
		}
		if (m_shader.pixel)
			result += "bool d_alpha_pass(float a, CONSTANTS)\n{\n"
				"\tif (U.alphaTest.x == 0.0) return true;\n"
				"\tfloat v = floor(saturate(a) * 255.0 + 0.5);\n\tfloat r = U.alphaTest.y;\n\tint f = int(U.alphaTest.z);\n"
				"\tif (f == 1) return false;\n\tif (f == 2) return v < r;\n\tif (f == 3) return v == r;\n"
				"\tif (f == 4) return v <= r;\n\tif (f == 5) return v > r;\n\tif (f == 6) return v != r;\n"
				"\tif (f == 7) return v >= r;\n\treturn true;\n}\n"
				"float d_fog_factor(float vertexFog, float depth, CONSTANTS)\n{\n"
				"\tint mode = int(U.fog.x);\n\tif (mode == 1) return saturate(vertexFog);\n"
				"\tif (mode == 2) return saturate(exp(-depth * U.fog.w));\n"
				"\tif (mode == 3) { float d = depth * U.fog.w; return saturate(exp(-d * d)); }\n"
				"\tif (mode == 4) return saturate((U.fog.z - depth) / max(U.fog.z - U.fog.y, 1.0e-6));\n"
				"\treturn 1.0;\n}\n";
		return result;
	}

	std::string declarations() const
	{
		std::string result;
		for (unsigned i = 0; i < m_temps; ++i)
			result += "\tfloat4 r" + text(i) + " = float4(0.0);\n";
		if (m_address)
			result += "\tint4 a0 = int4(0);\n";
		if (m_predicate)
			result += "\tbool4 p0 = bool4(false);\n";
		for (const auto index : m_textureRegisters)
			result += "\tfloat4 t" + text(index) + " = float4(0.0);\n";
		for (const auto index : m_legacyCoordinates)
			if (!m_textureRegisters.count(index))
				result += "\tfloat4 t" + text(index) + " = float4(0.0);\n";
		if (!m_shader.pixel)
		{
			result += "\tfloat4 oPos = float4(0.0, 0.0, 0.0, 1.0);\n\tfloat oFog = 0.0;\n\tfloat oPts = 0.0;\n";
			if (m_shader.major < 3)
			{
				result += "\tfloat4 oD0 = float4(0.0), oD1 = float4(0.0);\n";
				for (unsigned i = 0; i < 8; ++i)
					result += "\tfloat4 oT" + text(i) + " = float4(0.0);\n";
			}
			else
				for (const auto &[reg, slot] : m_outputs)
					result += "\tfloat4 o" + text(reg) + " = float4(0.0" + (slot.usage == UsagePosition && slot.index == 0 ?
						", 0.0, 0.0, 1.0" : "") + ");\n";
		}
		else
		{
			for (unsigned i = 0; i < 4; ++i)
				if (m_colorOutputs.count(i))
					result += "\tfloat4 oC" + text(i) + " = float4(0.0);\n";
			if (!m_colorOutputs.count(0))
				result += "\tfloat4 oC0 = float4(0.0);\n";
			if (m_interface.writesDepth)
				result += "\tfloat oDepth = 0.0;\n";
		}
		return result;
	}

	std::string vertexInputs() const
	{
		std::string result;
		if (m_msl)
		{
			result += "struct VertexIn {\n";
			for (const auto &[reg, slot] : m_inputs)
				result += "\tfloat4 v" + text(reg) + " [[attribute(" + text(reg) + ")]];\n";
			if (m_inputs.empty())
				result += "\tfloat4 unused [[attribute(0)]];\n";
			result += "};\n";
		}
		else
			for (const auto &[reg, slot] : m_inputs)
				result += "layout(location = " + text(reg) + ") in vec4 in_v" + text(reg) + ";\n";
		return result;
	}

	std::map<uint32_t, std::string> vertexOutputValues()
	{
		std::map<uint32_t, std::string> values;
		if (m_shader.major < 3)
		{
			for (const auto &[location, slot] : m_varyings)
			{
				if (slot.usage == UsageTexcoord)
					values[location] = "oT" + text(slot.index);
				else if (slot.usage == UsageColor)
					values[location] = "saturate(oD" + text(slot.index) + ")";
				else
					values[location] = "float4(saturate(oFog), 0.0, 0.0, 0.0)";
			}
			fillLegacyVaryings(values);
			return values;
		}
		for (const auto &[reg, slot] : m_outputs)
		{
			if (slot.usage == UsagePosition && slot.index == 0)
				continue;
			if (slot.usage == UsagePointSize)
				continue;
			const uint32_t location = slot.usage == UsageFog ? varyingFog : varyingLocation(slot.usage, slot.index);
			m_varyings[location] = slot;
			values[location] = "o" + text(reg);
		}
		fillLegacyVaryings(values);
		m_interface.varyings.clear();
		for (const auto &[location, slot] : m_varyings)
			m_interface.varyings.push_back({location, slot.usage, slot.index});
		return values;
	}

	void fillLegacyVaryings(std::map<uint32_t, std::string> &values)
	{
		for (uint32_t index = 0; index < 8; ++index)
			if (values.emplace(varyingTexcoord + index, "float4(0.0)").second)
				m_varyings[varyingTexcoord + index] = {UsageTexcoord, index};
		for (uint32_t index = 0; index < 2; ++index)
			if (values.emplace(varyingColor + index, "float4(0.0)").second)
				m_varyings[varyingColor + index] = {UsageColor, index};
		if (values.emplace(varyingFog, "float4(0.0)").second)
			m_varyings[varyingFog] = {UsageFog, 0};
	}

	std::string positionValue() const
	{
		if (m_shader.major < 3)
			return "oPos";
		for (const auto &[reg, slot] : m_outputs)
			if (slot.usage == UsagePosition && slot.index == 0)
				return "o" + text(reg);
		throw std::runtime_error("vertex shader without position output");
	}

	std::string vertexTextureParameters() const
	{
		std::string result;
		for (const auto &[slot, kind] : m_samplers)
			result += ", " + mslTextureType(kind) + " tex" + text(slot) + " [[texture(" + text(slot) + ")]], sampler smp" +
				text(slot) + " [[sampler(" + text(slot) + ")]]";
		return result;
	}

	std::string glslSamplers(unsigned base) const
	{
		std::string result;
		for (const auto &[slot, kind] : m_samplers)
			result += "layout(set = 0, binding = " + text(base + slot) + ") uniform " + glslSamplerType(kind) + " smp" +
				text(slot) + ";\n";
		return result;
	}

	std::string vertexEntry(const std::string &body)
	{
		const auto outputs = vertexOutputValues();
		m_interface.varyings.clear();
		for (const auto &[location, slot] : m_varyings)
			m_interface.varyings.push_back({location, slot.usage, slot.index});
		const std::string position = positionValue();
		const std::string fix = "\tfloat4 p = " + position + ";\n\tp.xy = p.xy * U.position.xy + U.position.zw * p.w;\n";
		std::string result = vertexInputs();
		if (m_msl)
		{
			result += "struct VertexOut {\n\tfloat4 position [[position, invariant]];\n";
			for (const auto &[location, value] : outputs)
				result += "\tfloat4 l" + text(location) + " [[user(locn" + text(location) + ")]];\n";
			result += "};\nvertex VertexOut retail_main(VertexIn input [[stage_in]], constant Constants &U [[buffer(" +
				text(mslVertexConstantBuffer) + ")]]" + vertexTextureParameters() + ")\n{\n";
			for (const auto &[reg, slot] : m_inputs)
				result += "\tfloat4 v" + text(reg) + " = input.v" + text(reg) + ";\n";
			result += declarations() + body + fix + "\tVertexOut out;\n\tout.position = p;\n";
			for (const auto &[location, value] : outputs)
				result += "\tout.l" + text(location) + " = " + value + ";\n";
			result += "\treturn out;\n}\n";
		}
		else
		{
			result += "invariant gl_Position;\n" + glslSamplers(glslVertexTextureBinding);
			for (const auto &[location, value] : outputs)
				result += "layout(location = " + text(location) + ") out vec4 out_l" + text(location) + ";\n";
			result += "void main()\n{\n";
			for (const auto &[reg, slot] : m_inputs)
				result += "\tvec4 v" + text(reg) + " = in_v" + text(reg) + ";\n";
			result += declarations() + body + fix + "\tgl_Position = p;\n";
			for (const auto &[location, value] : outputs)
				result += "\tout_l" + text(location) + " = " + value + ";\n";
			result += "}\n";
		}
		return result;
	}

	std::map<uint32_t, std::string> pixelInputLocations()
	{
		std::map<uint32_t, std::string> inputs;
		for (const auto &[reg, slot] : m_pixelInputs)
		{
			const uint32_t location = varyingLocation(slot.usage, slot.index);
			inputs[location] = "v" + text(reg);
			m_varyings[location] = {slot.usage, slot.index};
		}
		for (const auto index : m_pixelTexcoords)
		{
			inputs[varyingTexcoord + index] = "t" + text(index) + (legacyPixel() ? "_coord" : "");
			m_varyings[varyingTexcoord + index] = {UsageTexcoord, index};
		}
		for (const auto index : m_legacyCoordinates)
		{
			inputs[varyingTexcoord + index] = "t" + text(index) + "_coord";
			m_varyings[varyingTexcoord + index] = {UsageTexcoord, index};
		}
		if (m_shader.major < 3)
		{
			inputs[varyingFog] = "fog_in";
			m_varyings[varyingFog] = {UsageFog, 0};
		}
		m_interface.varyings.clear();
		for (const auto &[location, slot] : m_varyings)
			m_interface.varyings.push_back({location, slot.usage, slot.index});
		return inputs;
	}

	std::string pixelEpilogue() const
	{
		std::string result;
		if (legacyPixel())
			result += "\toC0 = r0;\n";
		if (m_shader.major < 3)
			result += "\toC0.xyz = mix(U.fogColor.xyz, oC0.xyz, d_fog_factor(fog_in.x, frag_depth, PASS_CONSTANTS));\n";
		result += "\tif (!d_alpha_pass(oC0.w, PASS_CONSTANTS)) DISCARD;\n";
		return result;
	}

	std::string pixelEntry(const std::string &body)
	{
		const auto inputs = pixelInputLocations();
		std::string result;
		const bool fragCoord = m_misc.count(0) || m_shader.major < 3;
		if (m_msl)
		{
			result += "struct PixelIn {\n\tfloat4 position [[position]];\n";
			for (const auto &[location, name] : inputs)
				result += "\tfloat4 l" + text(location) + " [[user(locn" + text(location) + ")]];\n";
			result += "};\nstruct PixelOut {\n";
			for (unsigned i = 0; i < 4; ++i)
				if (m_colorOutputs.count(i) || i == 0)
					result += "\tfloat4 c" + text(i) + " [[color(" + text(i) + ")]];\n";
			if (m_interface.writesDepth)
				result += "\tfloat depth [[depth(any)]];\n";
			result += "};\nfragment PixelOut retail_main(PixelIn input [[stage_in]], constant Constants &U [[buffer(" +
				text(mslPixelConstantBuffer) + ")]]";
			if (m_misc.count(1))
				result += ", bool front [[front_facing]]";
			for (const auto &[slot, kind] : m_samplers)
				result += ", " + mslTextureType(kind) + " tex" + text(slot) + " [[texture(" + text(slot) + ")]], sampler smp" +
					text(slot) + " [[sampler(" + text(slot) + ")]]";
			result += ")\n{\n";
			for (const auto &[location, name] : inputs)
				result += "\tfloat4 " + name + " = input.l" + text(location) + ";\n";
			if (fragCoord)
				result += "\tfloat4 vPos = float4(input.position.xy - 0.5, 0.0, 0.0);\n"
					"\tfloat frag_depth = 1.0 / input.position.w;\n";
			if (m_misc.count(1))
				result += "\tfloat4 vFace = float4(front ? 1.0 : -1.0);\n";
			result += declarations() + body + pixelEpilogue() + "\tPixelOut out;\n";
			for (unsigned i = 0; i < 4; ++i)
				if (m_colorOutputs.count(i) || i == 0)
					result += "\tout.c" + text(i) + " = oC" + text(i) + ";\n";
			if (m_interface.writesDepth)
				result += "\tout.depth = oDepth;\n";
			result += "\treturn out;\n}\n";
		}
		else
		{
			for (const auto &[location, name] : inputs)
				result += "layout(location = " + text(location) + ") in vec4 in_l" + text(location) + ";\n";
			result += glslSamplers(glslPixelTextureBinding);
			for (unsigned i = 0; i < 4; ++i)
				if (m_colorOutputs.count(i) || i == 0)
					result += "layout(location = " + text(i) + ") out vec4 out_c" + text(i) + ";\n";
			result += "void main()\n{\n";
			for (const auto &[location, name] : inputs)
				result += "\tvec4 " + name + " = in_l" + text(location) + ";\n";
			if (fragCoord)
				result += "\tvec4 vPos = vec4(gl_FragCoord.xy - 0.5, 0.0, 0.0);\n\tfloat frag_depth = 1.0 / gl_FragCoord.w;\n";
			if (m_misc.count(1))
				result += "\tvec4 vFace = vec4(gl_FrontFacing ? 1.0 : -1.0);\n";
			result += declarations() + body + pixelEpilogue();
			for (unsigned i = 0; i < 4; ++i)
				if (m_colorOutputs.count(i) || i == 0)
					result += "\tout_c" + text(i) + " = oC" + text(i) + ";\n";
			if (m_interface.writesDepth)
				result += "\tgl_FragDepth = oDepth;\n";
			result += "}\n";
		}
		return result;
	}

	static std::string mslTextureType(TextureKind kind)
	{
		switch (kind)
		{
			case TextureKind::Cube: return "texturecube<float>";
			case TextureKind::Volume: return "texture3d<float>";
			default: return "texture2d<float>";
		}
	}

	static std::string glslSamplerType(TextureKind kind)
	{
		switch (kind)
		{
			case TextureKind::Cube: return "samplerCube";
			case TextureKind::Volume: return "sampler3D";
			default: return "sampler2D";
		}
	}

	std::string registerName(uint32_t type, uint32_t index, bool write) const
	{
		const auto n = text(index);
		switch (type)
		{
			case RegTemp: return "r" + n;
			case RegInput:
				if (!m_shader.pixel)
					return "v" + n;
				return "v" + n;
			case RegConst:
			{
				const auto def = m_floatDefs.find(index);
				std::string value = def != m_floatDefs.end() ? literal4(def->second) : "U.c[" + n + "]";
				if (legacyPixel())
					value = "clamp(" + value + ", -1.0, 1.0)";
				return value;
			}
			case 3:
				if (m_shader.pixel)
					return legacyTextureRegisters() || write ? "t" + n : "t" + n + (legacyPixel() ? "_coord" : "");
				return "float4(a0)";
			case RegRasterOut:
				if (index == 0)
					return "oPos";
				if (index == 1)
					return write ? "oFog" : "float4(oFog)";
				return write ? "oPts" : "float4(oPts)";
			case RegAttrOut: return "oD" + n;
			case 6: return m_shader.major >= 3 ? "o" + n : "oT" + n;
			case RegConstInt:
			{
				const auto def = m_intDefs.find(index);
				return def != m_intDefs.end() ? intLiteral4(def->second) : "U.i[" + n + "]";
			}
			case RegColorOut: return "oC" + n;
			case RegDepthOut: return write ? "oDepth" : "float4(oDepth)";
			case RegConstBool:
			{
				const auto def = m_boolDefs.find(index);
				if (def != m_boolDefs.end())
					return def->second ? "true" : "false";
				return "(U.b[" + text(index / 4) + "][" + text(index % 4) + "] != 0)";
			}
			case RegLoop: return currentLoop();
			case RegMisc: return index ? "vFace" : "vPos";
			case RegPredicate: return "p0";
		}
		throw std::runtime_error("unsupported register type " + text(type));
	}

	std::string currentLoop() const
	{
		if (m_loopCounters.empty())
			throw std::runtime_error("aL read outside a loop");
		return m_loopCounters.back();
	}

	std::string relativeIndex(const Source &operand) const
	{
		if (operand.relativeType == RegLoop)
			return currentLoop() + " + " + text(operand.index);
		if (operand.relativeType == RegAddress)
			return "a0." + std::string(1, componentNames[operand.relativeComponent]) + " + " + text(operand.index);
		throw std::runtime_error("unsupported relative register");
	}

	std::string source(const Source &operand) const
	{
		std::string base;
		if (operand.relative)
		{
			if (operand.type != RegConst)
				throw std::runtime_error("relative addressing of a non constant register");
			base = "crel(PASS_CONSTANTS, " + relativeIndex(operand) + ")";
		}
		else if (operand.type == RegConstInt)
			base = "float4_cast(" + registerName(operand.type, operand.index, false) + ")";
		else if (operand.type == RegConstBool || operand.type == RegPredicate || operand.type == RegLoop)
			throw std::runtime_error("boolean or loop register used as a value");
		else
			base = registerName(operand.type, operand.index, false);
		if (operand.modifier == ModDz)
			base = "(" + base + " / (" + base + ").zzzz)";
		else if (operand.modifier == ModDw)
			base = "(" + base + " / (" + base + ").wwww)";
		if (operand.swizzle != std::array<uint8_t, 4>{0, 1, 2, 3})
		{
			base = "(" + base + ").";
			for (const auto component : operand.swizzle)
				base += componentNames[component];
		}
		switch (operand.modifier)
		{
			case ModNone: case ModDz: case ModDw: return base;
			case ModNeg: return "(-" + base + ")";
			case ModBias: return "(" + base + " - 0.5)";
			case ModBiasNeg: return "(-(" + base + " - 0.5))";
			case ModSign: return "(" + base + " * 2.0 - 1.0)";
			case ModSignNeg: return "(-(" + base + " * 2.0 - 1.0))";
			case ModComp: return "(1.0 - " + base + ")";
			case ModX2: return "(" + base + " * 2.0)";
			case ModX2Neg: return "(-(" + base + " * 2.0))";
			case ModAbs: return "abs(" + base + ")";
			case ModAbsNeg: return "(-abs(" + base + "))";
		}
		throw std::runtime_error("unsupported source modifier " + text(operand.modifier));
	}

	std::string boolSource(const Source &operand) const
	{
		if (operand.type == RegConstBool)
		{
			std::string value = registerName(operand.type, operand.index, false);
			return operand.modifier == ModNot ? "!" + value : value;
		}
		if (operand.type == RegPredicate)
		{
			const std::string value = "p0." + std::string(1, componentNames[operand.swizzle[0]]);
			return operand.modifier == ModNot ? "!" + value : value;
		}
		throw std::runtime_error("unsupported condition register");
	}

	std::string store(const Instruction &instruction, const std::string &value, const std::string &temporary = "t") const
	{
		const auto &destination = instruction.destination;
		const uint32_t mask = destination.mask ? destination.mask : 0xfu;
		std::string result = "\t{\n\t\tfloat4 " + temporary + " = " + value + ";\n";
		if (destination.shift > 0)
			result += "\t\t" + temporary + " *= " + text(1u << destination.shift) + ".0;\n";
		else if (destination.shift < 0)
			result += "\t\t" + temporary + " /= " + text(1u << -destination.shift) + ".0;\n";
		if (destination.saturate)
			result += "\t\t" + temporary + " = saturate(" + temporary + ");\n";
		if (destination.type == RegAddress && !m_shader.pixel)
		{
			const bool floorMode = m_shader.major < 2 || (instruction.opcode == OpMov && m_shader.major == 1);
			result += "\t\tint4 ai = " + std::string(floorMode ? "d_address_floor(" : "d_address(") + temporary + ");\n";
			for (unsigned i = 0; i < 4; ++i)
				if (mask & (1u << i))
					result += "\t\t" + predicateGuard(instruction, i) + "a0." + componentNames[i] + " = ai." + componentNames[i] + ";\n";
			return result + "\t}\n";
		}
		if (destination.type == RegPredicate)
			throw std::runtime_error("predicate written by an arithmetic instruction");
		const std::string target = registerName(destination.type, destination.index, true);
		const bool scalar = (destination.type == RegRasterOut && destination.index != 0) || destination.type == RegDepthOut;
		if (scalar)
		{
			result += "\t\t" + predicateGuard(instruction, 0) + target + " = " + temporary + ".x;\n";
			return result + "\t}\n";
		}
		if (instruction.predicated)
		{
			for (unsigned i = 0; i < 4; ++i)
				if (mask & (1u << i))
					result += "\t\t" + predicateGuard(instruction, i) + target + "." + componentNames[i] + " = " + temporary +
						"." + componentNames[i] + ";\n";
		}
		else
		{
			const std::string m = maskText(mask);
			result += "\t\t" + target + "." + m + " = " + temporary + "." + m + ";\n";
		}
		return result + "\t}\n";
	}

	std::string predicateGuard(const Instruction &instruction, unsigned component) const
	{
		if (!instruction.predicated)
			return {};
		return std::string("if (") + (instruction.predicateNot ? "!" : "") + "p0." +
			componentNames[instruction.predicateSwizzle[component]] + ") ";
	}

	std::string scalarSource(const Instruction &instruction, size_t index) const
	{
		Source copy = instruction.sources.at(index);
		const uint8_t component = copy.swizzle[0];
		copy.swizzle = {component, component, component, component};
		return "(" + source(copy) + ").x";
	}

	std::string value(const Instruction &instruction) const
	{
		const auto &s = instruction.sources;
		const auto src = [&](size_t i) { return source(s.at(i)); };
		const auto x = [&](size_t i) { return scalarSource(instruction, i); };
		const auto splat = [](const std::string &expression) { return "float4(" + expression + ")"; };
		switch (instruction.opcode)
		{
			case OpMov: case OpMova: return src(0);
			case OpAdd: return src(0) + " + " + src(1);
			case OpSub: return src(0) + " - " + src(1);
			case OpMul: return "d_mul(" + src(0) + ", " + src(1) + ")";
			case OpMad: return "d_mul(" + src(0) + ", " + src(1) + ") + " + src(2);
			case OpRcp: return splat("d_rcp(" + x(0) + ")");
			case OpRsq: return splat("d_rsq(" + x(0) + ")");
			case OpExp: return splat("exp2(" + x(0) + ")");
			case OpExpp:
				if (m_shader.major < 2)
					return "d_expp1(" + x(0) + ")";
				return splat("exp2(" + x(0) + ")");
			case OpLog: case OpLogp: return splat("d_log(" + x(0) + ")");
			case OpPow: return splat("d_pow(" + x(0) + ", " + x(1) + ")");
			case OpDp3: return splat("d_dp3(" + src(0) + ", " + src(1) + ")");
			case OpDp4: return splat("d_dp4(" + src(0) + ", " + src(1) + ")");
			case OpDp2Add: return splat("d_mul1((" + src(0) + ").x, (" + src(1) + ").x) + d_mul1((" + src(0) + ").y, (" +
				src(1) + ").y) + (" + src(2) + ").x");
			case OpMin: return "min(" + src(0) + ", " + src(1) + ")";
			case OpMax: return "max(" + src(0) + ", " + src(1) + ")";
			case OpSlt: return "d_slt(" + src(0) + ", " + src(1) + ")";
			case OpSge: return "d_sge(" + src(0) + ", " + src(1) + ")";
			case OpLit: return "d_lit(" + src(0) + ")";
			case OpDst: return "d_dst(" + src(0) + ", " + src(1) + ")";
			case OpFrc: return "d_frc(" + src(0) + ")";
			case OpNrm: return "d_nrm(" + src(0) + ")";
			case OpAbs: return "abs(" + src(0) + ")";
			case OpSgn: return "d_sgn(" + src(0) + ")";
			case OpCrs: return "d_crs(" + src(0) + ", " + src(1) + ")";
			case OpLrp: return src(2) + " + d_mul(" + src(0) + ", " + src(1) + " - " + src(2) + ")";
			case OpCmp: return "d_cmp(" + src(0) + ", " + src(1) + ", " + src(2) + ")";
			case OpCnd: return "d_cnd(" + src(0) + ", " + src(1) + ", " + src(2) + ")";
			case OpSinCos:
				return "float4(cos(" + x(0) + "), sin(" + x(0) + "), 0.0, 0.0)";
			case OpDsx: return "dfdx_(" + src(0) + ")";
			case OpDsy: return "dfdy_(" + src(0) + ")";
			case OpM4x4: case OpM4x3: case OpM3x4: case OpM3x3: case OpM3x2: return matrixValue(instruction);
		}
		throw std::runtime_error(std::string("unsupported opcode ") + opcodeName(instruction.opcode));
	}

	std::string matrixValue(const Instruction &instruction) const
	{
		unsigned rows = 4, columns = 4;
		switch (instruction.opcode)
		{
			case OpM4x3: rows = 3; break;
			case OpM3x4: columns = 3; break;
			case OpM3x3: rows = 3; columns = 3; break;
			case OpM3x2: rows = 2; columns = 3; break;
		}
		std::string result = "float4(";
		for (unsigned row = 0; row < 4; ++row)
		{
			if (row < rows)
			{
				Source matrix = instruction.sources.at(1);
				matrix.index += row;
				result += std::string(columns == 4 ? "d_dp4(" : "d_dp3(") + source(instruction.sources.at(0)) + ", " +
					source(matrix) + ")";
			}
			else
				result += "0.0";
			result += row < 3 ? ", " : ")";
		}
		return result;
	}

	std::string coissuePair(const Instruction &first, const Instruction &second)
	{
		return "\t{\n\tfloat4 ca = " + value(first) + ";\n\tfloat4 cb = " + value(second) + ";\n" + store(first, "ca", "t0_") +
			store(second, "cb", "t1_") + "\t}\n";
	}

	std::string sampleExpression(uint32_t slot, const std::string &coordinate, const std::string &mode,
		const std::string &argument, const std::string &argument2 = {}) const
	{
		const auto found = m_samplers.find(slot);
		if (found == m_samplers.end())
			throw std::runtime_error("sampler " + text(slot) + " is not declared");
		const TextureKind kind = found->second;
		const std::string coordinates = kind == TextureKind::Texture2D ? "(" + coordinate + ").xy" : "(" + coordinate + ").xyz";
		const std::string tex = "tex" + text(slot), smp = "smp" + text(slot);
		if (m_msl)
		{
			if (mode == "bias")
				return tex + ".sample(" + smp + ", " + coordinates + ", bias(" + argument + "))";
			if (mode == "lod")
				return tex + ".sample(" + smp + ", " + coordinates + ", level(" + argument + "))";
			if (mode == "grad")
			{
				const std::string gradient = kind == TextureKind::Cube ? "gradientcube" : kind == TextureKind::Volume ? "gradient3d" : "gradient2d";
				const std::string suffix = kind == TextureKind::Texture2D ? ".xy" : ".xyz";
				return tex + ".sample(" + smp + ", " + coordinates + ", " + gradient + "((" + argument + ")" + suffix + ", (" +
					argument2 + ")" + suffix + "))";
			}
			return tex + ".sample(" + smp + ", " + coordinates + ")";
		}
		if (mode == "bias")
			return "texture(" + smp + ", " + coordinates + ", " + argument + ")";
		if (mode == "lod")
			return "textureLod(" + smp + ", " + coordinates + ", " + argument + ")";
		if (mode == "grad")
		{
			const std::string suffix = kind == TextureKind::Texture2D ? ".xy" : ".xyz";
			return "textureGrad(" + smp + ", " + coordinates + ", (" + argument + ")" + suffix + ", (" + argument2 + ")" + suffix + ")";
		}
		return "texture(" + smp + ", " + coordinates + ")";
	}

	std::string projected(uint32_t slot, const std::string &coordinate) const
	{
		if (!(m_options.projectedTextures & (1u << slot)) || m_samplers.at(slot) == TextureKind::Cube)
			return coordinate;
		return "(" + coordinate + " / (" + coordinate + ").wwww)";
	}

	std::string samplerSwizzle(const Instruction &instruction, const std::string &expression) const
	{
		const auto &sampler = instruction.sources.at(1);
		if (sampler.swizzle == std::array<uint8_t, 4>{0, 1, 2, 3})
			return expression;
		std::string result = "(" + expression + ").";
		for (const auto component : sampler.swizzle)
			result += componentNames[component];
		return result;
	}

	std::string textureStatement(const Instruction &instruction)
	{
		const auto &s = instruction.sources;
		if (!legacyPixel())
		{
			const uint32_t slot = s.at(1).index;
			const std::string coordinate = source(s.at(0));
			std::string sample;
			if (instruction.opcode == OpTexldl)
				sample = sampleExpression(slot, coordinate, "lod", "(" + coordinate + ").w");
			else if (instruction.opcode == OpTexldd)
				sample = sampleExpression(slot, coordinate, "grad", source(s.at(2)), source(s.at(3)));
			else if (!m_shader.pixel)
				throw std::runtime_error("texld in a vertex shader");
			else if (instruction.control == 1)
				sample = sampleExpression(slot, "(" + coordinate + " / (" + coordinate + ").wwww)", "", "");
			else if (instruction.control == 2)
				sample = sampleExpression(slot, coordinate, "bias", "(" + coordinate + ").w");
			else
				sample = sampleExpression(slot, coordinate, "", "");
			return store(instruction, samplerSwizzle(instruction, sample));
		}
		const uint32_t stage = instruction.destination.index;
		if (m_shader.minor == 4)
		{
			const std::string coordinate = s.at(0).type == RegTexture ? "t" + text(s[0].index) + "_coord" : source(s.at(0));
			return store(instruction, sampleExpression(stage, projected(stage, coordinate), "", ""));
		}
		return store(instruction, sampleExpression(stage, projected(stage, "t" + text(stage) + "_coord"), "", ""));
	}

	std::string bumpStatement(const Instruction &instruction)
	{
		const uint32_t stage = instruction.destination.index;
		if (stage >= bumpStageCount)
			throw std::runtime_error("bump stage out of range");
		const std::string offset = source(instruction.sources.at(0));
		const std::string matrix = "U.bumpMatrix[" + text(stage) + "]";
		const std::string coordinate = "float4((t" + text(stage) + "_coord).x + " + matrix + ".x * (" + offset + ").x + " +
			matrix + ".z * (" + offset + ").y, (t" + text(stage) + "_coord).y + " + matrix + ".y * (" + offset + ").x + " +
			matrix + ".w * (" + offset + ").y, 0.0, 1.0)";
		std::string sample = sampleExpression(stage, coordinate, "", "");
		if (instruction.opcode == OpTexbeml)
			sample = "(" + sample + " * float4(float3(saturate((" + offset + ").z * U.bumpLuminance[" + text(stage) +
				"].x + U.bumpLuminance[" + text(stage) + "].y)), 1.0))";
		return store(instruction, sample);
	}

	std::string bemStatement(const Instruction &instruction)
	{
		const uint32_t stage = instruction.destination.index;
		const std::string a = source(instruction.sources.at(0)), b = source(instruction.sources.at(1));
		const std::string matrix = "U.bumpMatrix[" + text(stage) + "]";
		return store(instruction, "float4((" + a + ").x + " + matrix + ".x * (" + b + ").x + " + matrix + ".z * (" + b +
			").y, (" + a + ").y + " + matrix + ".y * (" + b + ").x + " + matrix + ".w * (" + b + ").y, 0.0, 0.0)");
	}

	std::string killStatement(const Instruction &instruction)
	{
		m_interface.discards = true;
		const auto &destination = instruction.destination;
		std::string reg;
		uint32_t mask = 0x7u;
		if (legacyTextureRegisters())
			reg = "t" + text(destination.index) + "_coord";
		else
		{
			reg = registerName(destination.type, destination.index, false);
			if (m_shader.major >= 2)
				mask = destination.mask ? destination.mask : 0xfu;
		}
		std::string condition;
		for (unsigned i = 0; i < 4; ++i)
			if (mask & (1u << i))
				condition += std::string(condition.empty() ? "" : " || ") + "(" + reg + ")." + componentNames[i] + " < 0.0";
		return "\tif (" + condition + ") DISCARD;\n";
	}

	std::string loopCount(const Source &operand, unsigned component) const
	{
		return "(" + registerName(RegConstInt, operand.index, false) + ")." + std::string(1, componentNames[component]);
	}

	std::string statement(const Instruction &instruction)
	{
		const auto &s = instruction.sources;
		switch (instruction.opcode)
		{
			case OpDcl: case OpDef: case OpDefi: case OpDefb: case OpNop: case OpPhase:
				return {};
			case OpTex: case OpTexldl: case OpTexldd:
				return textureStatement(instruction);
			case OpTexcoord:
				if (m_shader.minor == 4)
					return store(instruction, source(s.at(0)));
				return store(instruction, "float4(saturate((t" + text(instruction.destination.index) + "_coord).xyz), 1.0)");
			case OpTexbem: case OpTexbeml:
				return bumpStatement(instruction);
			case OpBem:
				return bemStatement(instruction);
			case OpTexkill:
				return killStatement(instruction);
			case OpRep:
			{
				const auto counter = "rep" + text(m_loopIndex++);
				++m_depth;
				m_loopStack.push_back(false);
				return "\tfor (int " + counter + " = 0; " + counter + " < min(" + loopCount(s.at(0), 0) + ", 255); ++" + counter +
					")\n\t{\n";
			}
			case OpLoop:
			{
				const auto id = text(m_loopIndex++);
				const auto counter = "loop" + id, aL = "aL" + id;
				const Source &constant = s.at(1);
				m_loopCounters.push_back(aL);
				m_loopStack.push_back(true);
				++m_depth;
				return "\tfor (int " + counter + " = 0, " + aL + " = " + loopCount(constant, 1) + "; " + counter + " < min(" +
					loopCount(constant, 0) + ", 255); ++" + counter + ", " + aL + " += " + loopCount(constant, 2) + ")\n\t{\n";
			}
			case OpEndRep: case OpEndLoop:
				if (m_loopStack.empty())
					throw std::runtime_error("loop end without a loop");
				if (m_loopStack.back())
					m_loopCounters.pop_back();
				m_loopStack.pop_back();
				--m_depth;
				return "\t}\n";
			case OpBreak:
				return "\tbreak;\n";
			case OpBreakc:
				return "\tif (d_compare(" + scalarSource(instruction, 0) + ", " + scalarSource(instruction, 1) + ", " +
					text(instruction.control) + ")) break;\n";
			case OpBreakp:
				return "\tif (" + boolSource(s.at(0)) + ") break;\n";
			case OpIf:
				++m_depth;
				return "\tif (" + boolSource(s.at(0)) + ")\n\t{\n";
			case OpIfc:
				if (instruction.control < 1 || instruction.control > 6)
					throw std::runtime_error("invalid comparison");
				++m_depth;
				return "\tif (d_compare(" + scalarSource(instruction, 0) + ", " + scalarSource(instruction, 1) + ", " +
					text(instruction.control) + "))\n\t{\n";
			case OpElse:
				return "\t}\n\telse\n\t{\n";
			case OpEndIf:
				--m_depth;
				return "\t}\n";
			case OpSetp:
			{
				if (instruction.control < 1 || instruction.control > 6)
					throw std::runtime_error("invalid comparison");
				std::string result = "\t{\n\t\tfloat4 sa = " + source(s.at(0)) + ";\n\t\tfloat4 sb = " + source(s.at(1)) + ";\n";
				for (unsigned i = 0; i < 4; ++i)
					if (instruction.destination.mask & (1u << i))
						result += "\t\tp0." + std::string(1, componentNames[i]) + " = d_compare(sa." + componentNames[i] + ", sb." +
							componentNames[i] + ", " + text(instruction.control) + ");\n";
				return result + "\t}\n";
			}
		}
		return store(instruction, value(instruction));
	}

	const Shader &m_shader;
	const Options &m_options;
	bool m_msl;
	Interface m_interface;
	std::map<uint32_t, std::array<uint32_t, 4>> m_floatDefs;
	std::map<uint32_t, std::array<uint32_t, 4>> m_intDefs;
	std::map<uint32_t, bool> m_boolDefs;
	std::map<uint32_t, VaryingSlot> m_inputs;
	std::map<uint32_t, VaryingSlot> m_outputs;
	std::map<uint32_t, VaryingSlot> m_pixelInputs;
	std::map<uint32_t, VaryingSlot> m_varyings;
	std::map<uint32_t, TextureKind> m_samplers;
	std::set<uint32_t> m_pixelTexcoords;
	std::set<uint32_t> m_legacyCoordinates;
	std::set<uint32_t> m_textureRegisters;
	std::set<uint32_t> m_colorOutputs;
	std::set<uint32_t> m_misc;
	std::vector<std::string> m_loopCounters;
	std::vector<bool> m_loopStack;
	unsigned m_temps = 0;
	unsigned m_loopIndex = 0;
	int m_depth = 0;
	bool m_address = false;
	bool m_predicate = false;
	bool m_declaredInputs = false;
};

}

std::optional<Translation> translate(const Shader &shader, const Options &options, std::string &error)
{
	try
	{
		return Emitter(shader, options).run();
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

std::optional<Translation> translate(std::span<const uint32_t> tokens, const Options &options, std::string &error)
{
	const auto shader = decode(tokens, error);
	if (!shader)
		return std::nullopt;
	return translate(*shader, options, error);
}

}
