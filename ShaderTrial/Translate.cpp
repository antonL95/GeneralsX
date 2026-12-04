#include "Translate.h"

#include <bit>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

namespace ShaderTrial
{

unsigned attributeLocation(uint32_t usage, uint32_t index)
{
	switch (usage)
	{
		case 0: return 0;
		case 3: return 1;
		case 5: return index < 2 ? 2 + index : 8 + index;
		case 10: return 4 + index;
		case 6: return 6;
		case 7: return 7;
	}
	throw std::runtime_error("unsupported vertex input usage " + std::to_string(usage));
}

namespace
{

const char *swizzleText = "xyzw";

std::string bits(uint32_t value)
{
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "BITS(0x%08xu)", value);
	return buffer;
}

class Emitter
{
public:
	Emitter(const Shader &shader, Dialect dialect) : m_shader(shader), m_dialect(dialect) {}

	std::string run()
	{
		collect();
		std::string body;
		for (const auto &instruction : m_shader.code)
			body += statement(instruction);
		return prelude() + (m_shader.pixel ? pixelEntry(body) : vertexEntry(body));
	}

private:
	void collect()
	{
		for (const auto &instruction : m_shader.code)
		{
			if (instruction.opcode == OpDef)
				m_floatDefs[instruction.destination.index] = instruction.literal;
			else if (instruction.opcode == OpDefi)
				m_intDefs[instruction.destination.index] = instruction.literal;
			else if (instruction.opcode == OpDcl)
			{
				if (instruction.destination.type == RegSampler)
				{
					if (instruction.samplerType != 2)
						throw std::runtime_error("only 2D samplers are handled");
					m_samplers.insert(instruction.destination.index);
				}
				else if (instruction.destination.type == RegInput && !m_shader.pixel)
					m_inputs[instruction.destination.index] = attributeLocation(instruction.usage, instruction.usageIndex);
				else if (m_shader.pixel)
					(instruction.destination.type == RegInput ? m_colors : m_texcoords).insert(instruction.destination.index);
			}
			for (const auto &source : instruction.sources)
				m_relative = m_relative || source.relative;
		}
	}

	std::string prelude() const
	{
		std::string text;
		if (m_dialect == Dialect::Msl)
			text = "#include <metal_stdlib>\nusing namespace metal;\n"
				"#define BITS(x) as_type<float>(x)\n"
				"#define DISCARD discard_fragment()\n"
				"struct Consts { float4 c[256]; int4 b[4]; float4 viewport; float4 alpha; };\n";
		else
			text = std::string("#version 450\n"
				"#define float4 vec4\n#define float3 vec3\n#define float2 vec2\n#define int4 ivec4\n"
				"#define rsqrt inversesqrt\n#define saturate(x) clamp(x, 0.0, 1.0)\n"
				"#define BITS(x) uintBitsToFloat(x)\n#define DISCARD discard\n"
				"layout(std140, set = 0, binding = ") + (m_shader.pixel ? "1" : "0") +
				") uniform Consts { vec4 c[256]; ivec4 b[4]; vec4 viewport; vec4 alpha; } U;\n";
		text +=
			"float d_rcp(float x) { return x == 1.0 ? 1.0 : 1.0 / x; }\n"
			"float d_rsq(float x) { float a = abs(x); return a == 1.0 ? 1.0 : rsqrt(a); }\n"
			"float d_log(float x) { return log2(abs(x)); }\n"
			"float d_pow(float a, float b) { return exp2(b * log2(abs(a))); }\n"
			"float4 d_lit(float4 s) { float4 r = float4(1.0, 0.0, 0.0, 1.0);"
			" float p = clamp(s.w, -127.9961, 127.9961);"
			" if (s.x > 0.0) { r.y = s.x; if (s.y > 0.0) r.z = exp2(p * log2(s.y)); } return r; }\n"
			"float4 d_dst(float4 a, float4 b) { return float4(1.0, a.y * b.y, a.z, b.w); }\n"
			"float4 d_nrm(float4 v) { float d = dot(v.xyz, v.xyz); if (d == 0.0) return float4(0.0); return v * rsqrt(d); }\n"
			"float4 d_slt(float4 a, float4 b) { return float4(a.x < b.x ? 1.0 : 0.0, a.y < b.y ? 1.0 : 0.0,"
			" a.z < b.z ? 1.0 : 0.0, a.w < b.w ? 1.0 : 0.0); }\n"
			"float4 d_sge(float4 a, float4 b) { return float4(a.x >= b.x ? 1.0 : 0.0, a.y >= b.y ? 1.0 : 0.0,"
			" a.z >= b.z ? 1.0 : 0.0, a.w >= b.w ? 1.0 : 0.0); }\n"
			"float4 d_cmp(float4 a, float4 b, float4 c) { return float4(a.x >= 0.0 ? b.x : c.x, a.y >= 0.0 ? b.y : c.y,"
			" a.z >= 0.0 ? b.z : c.z, a.w >= 0.0 ? b.w : c.w); }\n"
			"float4 d_frc(float4 x) { return x - floor(x); }\n"
			"float4 d_mul(float4 a, float4 b) { return float4(a.x == 0.0 || b.x == 0.0 ? 0.0 : a.x * b.x,"
			" a.y == 0.0 || b.y == 0.0 ? 0.0 : a.y * b.y, a.z == 0.0 || b.z == 0.0 ? 0.0 : a.z * b.z,"
			" a.w == 0.0 || b.w == 0.0 ? 0.0 : a.w * b.w); }\n";
		if (m_relative)
		{
			text += m_dialect == Dialect::Msl ? "float4 crel(constant Consts &U, int i)\n{\n" : "float4 crel(int i)\n{\n";
			text += "\tif (i < 0 || i > 255) return float4(0.0);\n";
			for (const auto &[index, literal] : m_floatDefs)
				text += "\tif (i == " + std::to_string(index) + ") return " + defLiteral(literal) + ";\n";
			text += "\treturn U.c[i];\n}\n";
		}
		return text;
	}

	static std::string defLiteral(const std::array<uint32_t, 4> &literal)
	{
		return "float4(" + bits(literal[0]) + ", " + bits(literal[1]) + ", " + bits(literal[2]) + ", " + bits(literal[3]) + ")";
	}

	std::string declarations() const
	{
		std::string text;
		for (unsigned i = 0; i < 12; ++i)
			text += "\tfloat4 r" + std::to_string(i) + " = float4(0.0);\n";
		text += "\tfloat4 t = float4(0.0);\n";
		if (!m_shader.pixel)
			text += "\tint4 a0 = int4(0);\n\tfloat4 oPos = float4(0.0, 0.0, 0.0, 1.0);\n"
				"\tfloat4 oD0 = float4(0.0), oD1 = float4(0.0), oFog = float4(0.0);\n"
				"\tfloat4 oT0 = float4(0.0), oT1 = float4(0.0), oT2 = float4(0.0), oT3 = float4(0.0);\n"
				"\tfloat4 oT4 = float4(0.0), oT5 = float4(0.0), oT6 = float4(0.0), oT7 = float4(0.0);\n";
		else
			text += "\tfloat4 oC0 = float4(0.0);\n";
		return text;
	}

	std::string vertexEntry(const std::string &body) const
	{
		std::string text;
		const std::string fix =
			"\tfloat4 p = oPos;\n\tp.xy = p.xy * U.viewport.xy + U.viewport.zw * p.w;\n";
		if (m_dialect == Dialect::Msl)
		{
			text += "struct VIn {\n";
			for (const auto &[reg, location] : m_inputs)
				text += "\tfloat4 v" + std::to_string(reg) + " [[attribute(" + std::to_string(location) + ")]];\n";
			text += "};\n" + varyingStruct() + "vertex V2F vmain(VIn input [[stage_in]], constant Consts &U [[buffer(1)]])\n{\n";
			for (const auto &[reg, location] : m_inputs)
				text += "\tfloat4 v" + std::to_string(reg) + " = input.v" + std::to_string(reg) + ";\n";
			text += declarations() + body + fix + "\tV2F o;\n\to.pos = p;\n";
			for (unsigned i = 0; i < 8; ++i)
				text += "\to.t" + std::to_string(i) + " = oT" + std::to_string(i) + ";\n";
			text += "\to.d0 = saturate(oD0);\n\to.d1 = saturate(oD1);\n\treturn o;\n}\n";
		}
		else
		{
			for (const auto &[reg, location] : m_inputs)
				text += "layout(location = " + std::to_string(location) + ") in vec4 v" + std::to_string(reg) + ";\n";
			for (unsigned i = 0; i < 8; ++i)
				text += "layout(location = " + std::to_string(varyingTexcoord + i) + ") out vec4 vt" + std::to_string(i) + ";\n";
			text += "layout(location = " + std::to_string(varyingColor) + ") out vec4 vd0;\n";
			text += "layout(location = " + std::to_string(varyingColor + 1) + ") out vec4 vd1;\n";
			text += "void main()\n{\n" + declarations() + body + fix + "\tgl_Position = vec4(p.x, -p.y, p.z, p.w);\n";
			for (unsigned i = 0; i < 8; ++i)
				text += "\tvt" + std::to_string(i) + " = oT" + std::to_string(i) + ";\n";
			text += "\tvd0 = saturate(oD0);\n\tvd1 = saturate(oD1);\n}\n";
		}
		return text;
	}

	std::string varyingStruct() const
	{
		std::string text = "struct V2F {\n\tfloat4 pos [[position]];\n";
		for (unsigned i = 0; i < 8; ++i)
			text += "\tfloat4 t" + std::to_string(i) + " [[user(locn" + std::to_string(varyingTexcoord + i) + ")]];\n";
		text += "\tfloat4 d0 [[user(locn" + std::to_string(varyingColor) + ")]];\n";
		text += "\tfloat4 d1 [[user(locn" + std::to_string(varyingColor + 1) + ")]];\n};\n";
		return text;
	}

	std::string pixelEntry(const std::string &body) const
	{
		std::string text;
		const std::string alpha = "\tif (U.alpha.x != 0.0 && !(oC0.w >= U.alpha.y)) DISCARD;\n";
		if (m_dialect == Dialect::Msl)
		{
			text += varyingStruct() + "fragment float4 fmain(V2F input [[stage_in]], constant Consts &U [[buffer(0)]]";
			for (const auto sampler : m_samplers)
				text += ", texture2d<float> tex" + std::to_string(sampler) + " [[texture(" + std::to_string(sampler) +
					")]], sampler smp" + std::to_string(sampler) + " [[sampler(" + std::to_string(sampler) + ")]]";
			text += ")\n{\n";
			for (const auto index : m_texcoords)
				text += "\tfloat4 t" + std::to_string(index) + "_in = input.t" + std::to_string(index) + ";\n";
			for (const auto index : m_colors)
				text += "\tfloat4 v" + std::to_string(index) + " = input.d" + std::to_string(index) + ";\n";
			text += declarations() + body + alpha + "\treturn oC0;\n}\n";
		}
		else
		{
			for (const auto index : m_texcoords)
				text += "layout(location = " + std::to_string(varyingTexcoord + index) + ") in vec4 t" +
					std::to_string(index) + "_in;\n";
			for (const auto index : m_colors)
				text += "layout(location = " + std::to_string(varyingColor + index) + ") in vec4 v" + std::to_string(index) + ";\n";
			for (const auto sampler : m_samplers)
				text += "layout(set = 0, binding = " + std::to_string(2 + sampler) + ") uniform sampler2D smp" +
					std::to_string(sampler) + ";\n";
			text += "layout(location = 0) out vec4 fragColor;\nvoid main()\n{\n" + declarations() + body + alpha +
				"\tfragColor = oC0;\n}\n";
		}
		return text;
	}

	std::string registerName(uint32_t type, uint32_t index) const
	{
		const auto n = std::to_string(index);
		switch (type)
		{
			case RegTemp:
				if (index >= 12)
					throw std::runtime_error("temp register out of range");
				return "r" + n;
			case RegInput: return "v" + n;
			case RegConst:
			{
				const auto def = m_floatDefs.find(index);
				return def != m_floatDefs.end() ? defLiteral(def->second) : "U.c[" + n + "]";
			}
			case 3: return m_shader.pixel ? "t" + n + "_in" : "float4(a0)";
			case RegRasterOut:
				if (index == 0)
					return "oPos";
				if (index == 1)
					return "oFog";
				break;
			case RegAttrOut: return "oD" + n;
			case RegTexcoordOut: return "oT" + n;
			case RegColorOut:
				if (index == 0)
					return "oC0";
				break;
		}
		throw std::runtime_error("unsupported register type " + std::to_string(type));
	}

	std::string source(const Source &operand) const
	{
		std::string base;
		if (operand.relative)
		{
			if (operand.type != RegConst || operand.relativeType != RegAddress)
				throw std::runtime_error("unsupported relative operand");
			const std::string index = "a0." + std::string(1, swizzleText[operand.relativeComponent]) + " + " +
				std::to_string(operand.index);
			base = m_dialect == Dialect::Msl ? "crel(U, " + index + ")" : "crel(" + index + ")";
		}
		else
			base = registerName(operand.type, operand.index);
		if (operand.swizzle != std::array<uint8_t, 4>{0, 1, 2, 3})
		{
			base = "(" + base + ").";
			for (const auto component : operand.swizzle)
				base += swizzleText[component];
		}
		switch (operand.modifier)
		{
			case 0: return base;
			case 1: return "(-" + base + ")";
			case 11: return "abs(" + base + ")";
			case 12: return "(-abs(" + base + "))";
		}
		throw std::runtime_error("unsupported source modifier " + std::to_string(operand.modifier));
	}

	std::string assign(const Instruction &instruction, const std::string &value) const
	{
		const auto &destination = instruction.destination;
		if (destination.shift)
			throw std::runtime_error("destination shift is not handled");
		std::string mask;
		for (unsigned i = 0; i < 4; ++i)
			if (destination.mask & (1u << i))
				mask += swizzleText[i];
		std::string text = "\tt = " + value + ";\n";
		if (destination.saturate)
			text += "\tt = saturate(t);\n";
		if (!m_shader.pixel && destination.type == RegAddress)
			return text + "\ta0." + mask + " = int4(floor(t + 0.5))." + mask + ";\n";
		return text + "\t" + registerName(destination.type, destination.index) + "." + mask + " = t." + mask + ";\n";
	}

	std::string scalar(const std::string &expression) const
	{
		return "float4(" + expression + ")";
	}

	std::string statement(const Instruction &instruction)
	{
		const auto &s = instruction.sources;
		const auto src = [&](size_t i) { return source(s.at(i)); };
		const auto x = [&](size_t i) { return "(" + src(i) + ").x"; };
		switch (instruction.opcode)
		{
			case OpDcl: case OpDef: case OpDefi: case OpNop:
				return {};
			case OpMov: return assign(instruction, src(0));
			case OpAdd: return assign(instruction, src(0) + " + " + src(1));
			case OpSub: return assign(instruction, src(0) + " - " + src(1));
			case OpMul: return assign(instruction, "d_mul(" + src(0) + ", " + src(1) + ")");
			case OpMad: return assign(instruction, "d_mul(" + src(0) + ", " + src(1) + ") + " + src(2));
			case OpRcp: return assign(instruction, scalar("d_rcp(" + x(0) + ")"));
			case OpRsq: return assign(instruction, scalar("d_rsq(" + x(0) + ")"));
			case OpExp: return assign(instruction, scalar("exp2(" + x(0) + ")"));
			case OpLog: return assign(instruction, scalar("d_log(" + x(0) + ")"));
			case OpPow: return assign(instruction, scalar("d_pow(" + x(0) + ", " + x(1) + ")"));
			case OpDp3: return assign(instruction, scalar("dot((" + src(0) + ").xyz, (" + src(1) + ").xyz)"));
			case OpDp4: return assign(instruction, scalar("dot(" + src(0) + ", " + src(1) + ")"));
			case OpMin: return assign(instruction, "min(" + src(0) + ", " + src(1) + ")");
			case OpMax: return assign(instruction, "max(" + src(0) + ", " + src(1) + ")");
			case OpSlt: return assign(instruction, "d_slt(" + src(0) + ", " + src(1) + ")");
			case OpSge: return assign(instruction, "d_sge(" + src(0) + ", " + src(1) + ")");
			case OpLit: return assign(instruction, "d_lit(" + src(0) + ")");
			case OpDst: return assign(instruction, "d_dst(" + src(0) + ", " + src(1) + ")");
			case OpFrc: return assign(instruction, "d_frc(" + src(0) + ")");
			case OpNrm: return assign(instruction, "d_nrm(" + src(0) + ")");
			case OpAbs: return assign(instruction, "abs(" + src(0) + ")");
			case OpLrp: return assign(instruction, src(2) + " + d_mul(" + src(0) + ", " + src(1) + " - " + src(2) + ")");
			case OpCmp: return assign(instruction, "d_cmp(" + src(0) + ", " + src(1) + ", " + src(2) + ")");
			case OpMova: return assign(instruction, src(0));
			case OpSinCos: return assign(instruction, "float4(cos(" + x(0) + "), sin(" + x(0) + "), 0.0, 0.0)");
			case OpTex:
			{
				if (!m_shader.pixel || instruction.control)
					throw std::runtime_error("only plain texld is handled");
				const auto sampler = std::to_string(s.at(1).index);
				const auto coordinate = "(" + src(0) + ").xy";
				return assign(instruction, m_dialect == Dialect::Msl ?
					"tex" + sampler + ".sample(smp" + sampler + ", " + coordinate + ")" :
					"texture(smp" + sampler + ", " + coordinate + ")");
			}
			case OpRep:
			{
				const auto def = m_intDefs.find(s.at(0).index);
				if (def == m_intDefs.end())
					throw std::runtime_error("rep needs a defi constant");
				const auto loop = "L" + std::to_string(m_loops++);
				return "\tfor (int " + loop + " = 0; " + loop + " < " + std::to_string(static_cast<int32_t>(def->second[0])) +
					"; ++" + loop + ")\n\t{\n";
			}
			case OpEndRep: case OpEndIf: return "\t}\n";
			case OpElse: return "\t}\n\telse\n\t{\n";
			case OpIf:
			{
				const auto index = s.at(0).index;
				return "\tif (U.b[" + std::to_string(index / 4) + "][" + std::to_string(index % 4) + "] != 0)\n\t{\n";
			}
			case OpIfc:
			{
				static const char *comparisons[] = {"", ">", "==", ">=", "<", "!=", "<="};
				if (instruction.control < 1 || instruction.control > 6)
					throw std::runtime_error("invalid ifc comparison");
				return "\tif (" + x(0) + " " + comparisons[instruction.control] + " " + x(1) + ")\n\t{\n";
			}
		}
		throw std::runtime_error(std::string("unsupported opcode ") + opcodeName(instruction.opcode));
	}

	const Shader &m_shader;
	Dialect m_dialect;
	std::map<uint32_t, std::array<uint32_t, 4>> m_floatDefs;
	std::map<uint32_t, std::array<uint32_t, 4>> m_intDefs;
	std::map<uint32_t, unsigned> m_inputs;
	std::set<uint32_t> m_samplers;
	std::set<uint32_t> m_texcoords;
	std::set<uint32_t> m_colors;
	bool m_relative = false;
	unsigned m_loops = 0;
};

}

std::optional<std::string> translate(const Shader &shader, Dialect dialect, std::string &error)
{
	if (shader.major != 2 || shader.minor != 0)
	{
		error = "only shader model 2.0 is handled in this trial";
		return std::nullopt;
	}
	try
	{
		return Emitter(shader, dialect).run();
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

}
