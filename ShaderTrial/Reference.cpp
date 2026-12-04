#include "Reference.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace ShaderTrial
{
namespace
{

float multiply(float a, float b)
{
	return a == 0.0f || b == 0.0f ? 0.0f : a * b;
}

float reciprocal(float x)
{
	return x == 1.0f ? 1.0f : 1.0f / x;
}

float reciprocalRoot(float x)
{
	const float a = std::fabs(x);
	return a == 1.0f ? 1.0f : 1.0f / std::sqrt(a);
}

Vec4 splat(float value)
{
	return {value, value, value, value};
}

struct Jumps
{
	std::vector<size_t> target;
};

Jumps matchFlow(const Shader &shader)
{
	Jumps jumps;
	jumps.target.assign(shader.code.size(), 0);
	std::vector<size_t> stack;
	for (size_t i = 0; i < shader.code.size(); ++i)
	{
		switch (shader.code[i].opcode)
		{
			case OpRep: case OpIf: case OpIfc:
				stack.push_back(i);
				break;
			case OpElse:
				if (stack.empty())
					throw std::runtime_error("else without if");
				jumps.target[stack.back()] = i;
				stack.back() = i;
				break;
			case OpEndRep: case OpEndIf:
				if (stack.empty())
					throw std::runtime_error("unbalanced flow");
				jumps.target[stack.back()] = i;
				jumps.target[i] = stack.back();
				stack.pop_back();
				break;
		}
	}
	if (!stack.empty())
		throw std::runtime_error("unclosed flow");
	return jumps;
}

class Machine
{
public:
	Machine(const Shader &shader, const StageInput &input, const ConstantBlock &constants, const SampleFunction &sample)
		: m_shader(shader), m_input(input), m_sample(sample)
	{
		for (unsigned i = 0; i < constantRegisters; ++i)
			std::copy_n(constants.c[i], 4, m_constants[i].begin());
		for (unsigned i = 0; i < 16; ++i)
			m_booleans[i] = constants.b[i / 4][i % 4];
		for (const auto &instruction : shader.code)
		{
			if (instruction.opcode == OpDef)
				for (unsigned j = 0; j < 4; ++j)
					m_constants[instruction.destination.index][j] = std::bit_cast<float>(instruction.literal[j]);
			else if (instruction.opcode == OpDefi)
				m_integers[instruction.destination.index] = static_cast<int32_t>(instruction.literal[0]);
			else if (instruction.opcode == OpDcl && shader.major >= 3)
				declareSemantic(instruction);
		}
	}

	StageOutput run()
	{
		const auto jumps = matchFlow(m_shader);
		std::vector<int> counters;
		for (size_t pc = 0; pc < m_shader.code.size(); ++pc)
		{
			const auto &instruction = m_shader.code[pc];
			switch (instruction.opcode)
			{
				case OpDcl: case OpDef: case OpDefi: case OpNop:
					continue;
				case OpRep:
				{
					const int count = m_integers[instruction.sources.at(0).index];
					if (count <= 0)
						pc = jumps.target[pc];
					else
						counters.push_back(count);
					continue;
				}
				case OpEndRep:
					if (--counters.back() > 0)
						pc = jumps.target[pc];
					else
						counters.pop_back();
					continue;
				case OpIf:
					if (!m_booleans[instruction.sources.at(0).index])
						pc = jumps.target[pc];
					continue;
				case OpIfc:
				{
					const float a = read(instruction.sources.at(0))[0], b = read(instruction.sources.at(1))[0];
					bool pass = false;
					switch (instruction.control)
					{
						case 1: pass = a > b; break;
						case 2: pass = a == b; break;
						case 3: pass = a >= b; break;
						case 4: pass = a < b; break;
						case 5: pass = a != b; break;
						case 6: pass = a <= b; break;
					}
					if (!pass)
						pc = jumps.target[pc];
					continue;
				}
				case OpElse:
					pc = jumps.target[pc];
					continue;
				case OpEndIf:
					continue;
			}
			write(instruction, compute(instruction));
		}
		return m_output;
	}

private:
	static constexpr uint32_t usagePosition = 0, usageTexcoord = 5, usageColor = 10, usageFog = 11;

	void declareSemantic(const Instruction &instruction)
	{
		const uint32_t usage = instruction.usage, index = instruction.usageIndex;
		const uint32_t slot = instruction.destination.index;
		if (!m_shader.pixel && instruction.destination.type == RegTexcoordOut)
		{
			Vec4 *target = usage == usagePosition && index == 0 ? &m_output.position :
				usage == usageColor ? &m_output.colors.at(index) : usage == usageTexcoord ? &m_output.texcoords.at(index) :
				usage == usageFog && index == 0 ? &m_fog : nullptr;
			if (!target)
				throw std::runtime_error("vs_3_0 output usage " + std::to_string(usage) + " is not interpolated by the interpreter");
			m_semanticOutputs.at(slot) = target;
		}
		else if (m_shader.pixel && instruction.destination.type == RegInput)
		{
			if (usage == usageColor)
				m_semanticInputs.at(slot) = m_input.registers.at(index);
			else if (usage == usageTexcoord)
				m_semanticInputs.at(slot) = m_input.texcoords.at(index);
			else
				throw std::runtime_error("ps_3_0 input usage " + std::to_string(usage) + " is not interpolated by the interpreter");
		}
	}

	Vec4 registerValue(uint32_t type, uint32_t index, int offset) const
	{
		switch (type)
		{
			case RegTemp: return m_temps.at(index);
			case RegInput: return m_shader.pixel && m_shader.major >= 3 ? m_semanticInputs.at(index) : m_input.registers.at(index);
			case RegConst:
			{
				const int at = static_cast<int>(index) + offset;
				return at < 0 || at >= static_cast<int>(constantRegisters) ? Vec4{} : m_constants[static_cast<size_t>(at)];
			}
			case 3:
				if (m_shader.pixel)
					return m_input.texcoords.at(index);
				return {float(m_address[0]), float(m_address[1]), float(m_address[2]), float(m_address[3])};
		}
		throw std::runtime_error("unsupported register read");
	}

	Vec4 read(const Source &source) const
	{
		const int offset = source.relative ? m_address[source.relativeComponent] : 0;
		const Vec4 value = registerValue(source.type, source.index, offset);
		Vec4 result;
		for (unsigned i = 0; i < 4; ++i)
			result[i] = value[source.swizzle[i]];
		for (auto &component : result)
		{
			if (source.modifier == 11 || source.modifier == 12)
				component = std::fabs(component);
			if (source.modifier == 1 || source.modifier == 12)
				component = -component;
		}
		return result;
	}

	Vec4 compute(const Instruction &instruction) const
	{
		const auto src = [&](size_t i) { return read(instruction.sources.at(i)); };
		Vec4 r{};
		switch (instruction.opcode)
		{
			case OpMov: case OpMova: return src(0);
			case OpAdd: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = a[i] + b[i]; return r; }
			case OpSub: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = a[i] - b[i]; return r; }
			case OpMul: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = multiply(a[i], b[i]); return r; }
			case OpMad:
			{
				const auto a = src(0), b = src(1), c = src(2);
				for (unsigned i = 0; i < 4; ++i)
					r[i] = multiply(a[i], b[i]) + c[i];
				return r;
			}
			case OpLrp:
			{
				const auto a = src(0), b = src(1), c = src(2);
				for (unsigned i = 0; i < 4; ++i)
					r[i] = c[i] + multiply(a[i], b[i] - c[i]);
				return r;
			}
			case OpRcp: return splat(reciprocal(src(0)[0]));
			case OpRsq: return splat(reciprocalRoot(src(0)[0]));
			case OpExp: return splat(std::exp2(src(0)[0]));
			case OpLog: return splat(std::log2(std::fabs(src(0)[0])));
			case OpPow: return splat(std::exp2(src(1)[0] * std::log2(std::fabs(src(0)[0]))));
			case OpDp3: { const auto a = src(0), b = src(1); return splat(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]); }
			case OpDp4: { const auto a = src(0), b = src(1); return splat(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]); }
			case OpMin: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = std::min(a[i], b[i]); return r; }
			case OpMax: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = std::max(a[i], b[i]); return r; }
			case OpSlt: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = a[i] < b[i] ? 1.0f : 0.0f; return r; }
			case OpSge: { const auto a = src(0), b = src(1); for (unsigned i = 0; i < 4; ++i) r[i] = a[i] >= b[i] ? 1.0f : 0.0f; return r; }
			case OpFrc: { const auto a = src(0); for (unsigned i = 0; i < 4; ++i) r[i] = a[i] - std::floor(a[i]); return r; }
			case OpAbs: { const auto a = src(0); for (unsigned i = 0; i < 4; ++i) r[i] = std::fabs(a[i]); return r; }
			case OpCmp:
			{
				const auto a = src(0), b = src(1), c = src(2);
				for (unsigned i = 0; i < 4; ++i)
					r[i] = a[i] >= 0.0f ? b[i] : c[i];
				return r;
			}
			case OpLit:
			{
				const auto s = src(0);
				r = {1.0f, 0.0f, 0.0f, 1.0f};
				const float p = std::clamp(s[3], -127.9961f, 127.9961f);
				if (s[0] > 0.0f)
				{
					r[1] = s[0];
					if (s[1] > 0.0f)
						r[2] = std::exp2(p * std::log2(s[1]));
				}
				return r;
			}
			case OpDst: { const auto a = src(0), b = src(1); return {1.0f, a[1] * b[1], a[2], b[3]}; }
			case OpNrm:
			{
				const auto a = src(0);
				const float d = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
				if (d == 0.0f)
					return {};
				const float f = 1.0f / std::sqrt(d);
				for (unsigned i = 0; i < 4; ++i)
					r[i] = a[i] * f;
				return r;
			}
			case OpSinCos: { const float a = src(0)[0]; return {std::cos(a), std::sin(a), 0.0f, 0.0f}; }
			case OpTex:
			{
				const auto coordinate = src(0);
				return m_sample(instruction.sources.at(1).index, coordinate[0], coordinate[1], coordinate[2]);
			}
		}
		throw std::runtime_error(std::string("interpreter lacks opcode ") + opcodeName(instruction.opcode));
	}

	void write(const Instruction &instruction, Vec4 value)
	{
		const auto &destination = instruction.destination;
		if (destination.saturate)
			for (auto &component : value)
				component = std::clamp(component, 0.0f, 1.0f);
		Vec4 *target = nullptr;
		switch (destination.type)
		{
			case RegTemp: target = &m_temps.at(destination.index); break;
			case RegRasterOut:
				if (destination.index == 0)
					target = &m_output.position;
				else
					target = &m_fog;
				break;
			case RegAttrOut: target = &m_output.colors.at(destination.index); break;
			case RegTexcoordOut:
				target = m_shader.major >= 3 ? m_semanticOutputs.at(destination.index) : &m_output.texcoords.at(destination.index);
				break;
			case RegColorOut: target = &m_output.color; break;
			case 3:
				if (!m_shader.pixel)
				{
					for (unsigned i = 0; i < 4; ++i)
						if (destination.mask & (1u << i))
							m_address[i] = static_cast<int>(std::floor(value[i] + 0.5f));
					return;
				}
				break;
		}
		if (!target)
			throw std::runtime_error("unsupported destination");
		for (unsigned i = 0; i < 4; ++i)
			if (destination.mask & (1u << i))
				(*target)[i] = value[i];
	}

	const Shader &m_shader;
	const StageInput &m_input;
	const SampleFunction &m_sample;
	std::array<Vec4, constantRegisters> m_constants{};
	std::array<int, 16> m_booleans{};
	std::array<int, 16> m_integers{};
	std::array<Vec4, 32> m_temps{};
	std::array<int, 4> m_address{};
	Vec4 m_fog{};
	StageOutput m_output;
	std::array<Vec4 *, 12> m_semanticOutputs{};
	std::array<Vec4, 12> m_semanticInputs{};
};

float wrapCoordinate(float coordinate, uint32_t mode)
{
	if (mode == 3)
		return std::clamp(coordinate, 0.0f, 1.0f);
	return coordinate - std::floor(coordinate);
}

}

StageOutput execute(const Shader &shader, const StageInput &input, const ConstantBlock &constants,
	const SampleFunction &sample)
{
	return Machine(shader, input, constants, sample).run();
}

StageInput vertexInput(const Shader &vs, const CapturedVertex &vertex)
{
	StageInput input;
	for (const auto &instruction : vs.code)
	{
		if (instruction.opcode != OpDcl || instruction.destination.type != RegInput)
			continue;
		Vec4 value{0.0f, 0.0f, 0.0f, 1.0f};
		switch (attributeLocation(instruction.usage, instruction.usageIndex))
		{
			case 0: value = {vertex.position[0], vertex.position[1], vertex.position[2], 1.0f}; break;
			case 1: value = {vertex.normal[0], vertex.normal[1], vertex.normal[2], 1.0f}; break;
			case 2: value = {vertex.uv[0], vertex.uv[1], 0.0f, 1.0f}; break;
			case 3: value = {vertex.uv1[0], vertex.uv1[1], 0.0f, 1.0f}; break;
			case 6: value = {vertex.tangent[0], vertex.tangent[1], vertex.tangent[2], 1.0f}; break;
			case 7: value = {vertex.bitangent[0], vertex.bitangent[1], vertex.bitangent[2], 1.0f}; break;
			case 4:
				value = {float((vertex.color >> 16) & 255u) / 255.0f, float((vertex.color >> 8) & 255u) / 255.0f,
					float(vertex.color & 255u) / 255.0f, float((vertex.color >> 24) & 255u) / 255.0f};
				break;
			default: throw std::runtime_error("vertex input not in the capture");
		}
		input.registers.at(instruction.destination.index) = value;
	}
	return input;
}

Vec4 sampleImage(const CapturedSampler &sampler, float u, float v, float w)
{
	uint32_t address[3]{1, 1, 1};
	for (const auto &[state, value] : sampler.states)
		if (state >= 1 && state <= 3)
			address[state - 1] = value;
	const auto &image = sampler.image;
	const uint32_t size[3]{image.width, image.height, image.volume ? image.depth : 1u};
	const float coordinate[3]{u, v, w};
	int base[3];
	float weight[3];
	for (unsigned axis = 0; axis < 3; ++axis)
	{
		const float position = axis < 2 || image.volume ?
			wrapCoordinate(coordinate[axis], address[axis]) * float(size[axis]) - 0.5f : 0.0f;
		const float whole = std::floor(position);
		base[axis] = static_cast<int>(whole);
		weight[axis] = position - whole;
	}
	const auto wrap = [](int t, int extent, uint32_t mode) {
		if (mode == 3)
			return std::clamp(t, 0, extent - 1);
		return ((t % extent) + extent) % extent;
	};
	Vec4 result{};
	for (unsigned corner = 0; corner < 8; ++corner)
	{
		float factor = 1.0f;
		size_t at = 0;
		size_t stride = 1;
		for (unsigned axis = 0; axis < 3; ++axis)
		{
			const unsigned step = (corner >> axis) & 1u;
			factor *= step ? weight[axis] : 1.0f - weight[axis];
			at += static_cast<size_t>(wrap(base[axis] + static_cast<int>(step), static_cast<int>(size[axis]), address[axis])) * stride;
			stride *= size[axis];
		}
		if (factor == 0.0f)
			continue;
		for (unsigned channel = 0; channel < 4; ++channel)
			result[channel] += factor * float(image.rgba[at * 4 + channel]) / 255.0f;
	}
	return result;
}

Frame renderReference(const Capture &capture, const Shader &vs, const Shader &ps, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height)
{
	const SampleFunction noSampler = [](uint32_t, float, float, float) -> Vec4 { throw std::runtime_error("vertex texture fetch"); };
	std::vector<StageOutput> vertices;
	vertices.reserve(capture.vertices.size());
	for (const auto &vertex : capture.vertices)
	{
		auto output = execute(vs, vertexInput(vs, vertex), vsConstants, noSampler);
		auto &p = output.position;
		p[0] = p[0] * vsConstants.viewport[0] + vsConstants.viewport[2] * p[3];
		p[1] = p[1] * vsConstants.viewport[1] + vsConstants.viewport[3] * p[3];
		for (auto &color : output.colors)
			for (auto &component : color)
				component = std::clamp(component, 0.0f, 1.0f);
		vertices.push_back(output);
	}
	std::vector<uint32_t> indices;
	indices.reserve(capture.indices.size());
	const auto blend = [](const StageOutput &a, const StageOutput &b, float f) {
		StageOutput out;
		for (unsigned i = 0; i < 4; ++i)
		{
			out.position[i] = a.position[i] + f * (b.position[i] - a.position[i]);
			for (unsigned c = 0; c < 8; ++c)
				out.texcoords[c][i] = a.texcoords[c][i] + f * (b.texcoords[c][i] - a.texcoords[c][i]);
			for (unsigned c = 0; c < 2; ++c)
				out.colors[c][i] = a.colors[c][i] + f * (b.colors[c][i] - a.colors[c][i]);
		}
		return out;
	};
	for (size_t t = 0; t + 2 < capture.indices.size(); t += 3)
	{
		const std::array<uint32_t, 3> corner{capture.indices[t], capture.indices[t + 1], capture.indices[t + 2]};
		unsigned inside = 0;
		for (const auto index : corner)
			inside += vertices[index].position[2] >= 0.0f;
		if (inside == 3)
		{
			indices.insert(indices.end(), corner.begin(), corner.end());
			continue;
		}
		if (inside == 0)
			continue;
		std::vector<uint32_t> polygon;
		for (unsigned k = 0; k < 3; ++k)
		{
			const uint32_t from = corner[k], to = corner[(k + 1) % 3];
			const float d0 = vertices[from].position[2], d1 = vertices[to].position[2];
			if (d0 >= 0.0f)
				polygon.push_back(from);
			if ((d0 >= 0.0f) != (d1 >= 0.0f))
			{
				vertices.push_back(blend(vertices[from], vertices[to], d0 / (d0 - d1)));
				polygon.push_back(static_cast<uint32_t>(vertices.size() - 1));
			}
		}
		for (size_t k = 1; k + 1 < polygon.size(); ++k)
			indices.insert(indices.end(), {polygon[0], polygon[k], polygon[k + 1]});
	}
	const float scaleX = std::fabs(vsConstants.viewport[0]), scaleY = std::fabs(vsConstants.viewport[1]);
	const float frustumLeft = (vsConstants.viewport[2] - scaleX + 1.0f) * 0.5f * float(width);
	const float frustumRight = (vsConstants.viewport[2] + scaleX + 1.0f) * 0.5f * float(width);
	const float frustumTop = (1.0f - vsConstants.viewport[3] - scaleY) * 0.5f * float(height);
	const float frustumBottom = (1.0f - vsConstants.viewport[3] + scaleY) * 0.5f * float(height);
	Frame frame;
	frame.width = width;
	frame.height = height;
	frame.rgba.assign(static_cast<size_t>(width) * height * 4, 0.0f);
	frame.reliable.assign(static_cast<size_t>(width) * height, 0);
	frame.routes.assign(static_cast<size_t>(width) * height, 1);
	struct Fragment
	{
		uint32_t at;
		uint32_t triangle;
		float z;
		float w;
		float edge;
		std::array<float, 3> weights;
	};
	std::vector<Fragment> fragments;
	std::vector<float> nearMissZ(static_cast<size_t>(width) * height, std::numeric_limits<float>::infinity());
	constexpr float jitter = 0.02f;
	constexpr float edgeTie = 0.02f;
	constexpr float depthTie = 2.0e-6f;
	constexpr float alphaTie = 4.0f / 255.0f;
	const SampleFunction sample = [&](uint32_t slot, float u, float v, float w) -> Vec4 {
		for (const auto &sampler : capture.samplers)
			if (sampler.slot == slot)
				return sampleImage(sampler, u, v, w);
		return {1.0f, 1.0f, 1.0f, 1.0f};
	};
	std::vector<std::array<std::array<float, 4>, 3>> screens(indices.size() / 3);
	std::vector<float> areas(screens.size(), 0.0f);
	for (size_t t = 0; t + 2 < indices.size(); t += 3)
	{
		auto &screen = screens[t / 3];
		bool clipped = false;
		for (unsigned k = 0; k < 3; ++k)
		{
			const auto &p = vertices[indices[t + k]].position;
			if (p[3] <= 0.0f)
				clipped = true;
			const float w = p[3];
			screen[k] = {(p[0] / w * 0.5f + 0.5f) * float(width), (0.5f - p[1] / w * 0.5f) * float(height), p[2] / w, 1.0f / w};
		}
		if (clipped)
			continue;
		const float area = (screen[1][0] - screen[0][0]) * (screen[2][1] - screen[0][1]) -
			(screen[2][0] - screen[0][0]) * (screen[1][1] - screen[0][1]);
		if (area == 0.0f)
			continue;
		areas[t / 3] = area;
		const int minX = std::max(0, static_cast<int>(std::floor(std::min({screen[0][0], screen[1][0], screen[2][0]}))));
		const int maxX = std::min(static_cast<int>(width) - 1, static_cast<int>(std::ceil(std::max({screen[0][0], screen[1][0], screen[2][0]}))));
		const int minY = std::max(0, static_cast<int>(std::floor(std::min({screen[0][1], screen[1][1], screen[2][1]}))));
		const int maxY = std::min(static_cast<int>(height) - 1, static_cast<int>(std::ceil(std::max({screen[0][1], screen[1][1], screen[2][1]}))));
		for (int y = minY; y <= maxY; ++y)
			for (int x = minX; x <= maxX; ++x)
			{
				const float px = float(x) + 0.5f, py = float(y) + 0.5f;
				std::array<float, 3> b;
				float closest = std::numeric_limits<float>::infinity();
				float outside = 0.0f;
				for (unsigned k = 0; k < 3; ++k)
				{
					const auto &p0 = screen[(k + 1) % 3];
					const auto &p1 = screen[(k + 2) % 3];
					const float edge = (p1[0] - p0[0]) * (py - p0[1]) - (p1[1] - p0[1]) * (px - p0[0]);
					b[k] = edge / area;
					const float length = std::hypot(p1[0] - p0[0], p1[1] - p0[1]);
					const float distance = length > 0.0f ? std::fabs(edge) / length : 0.0f;
					closest = std::min(closest, distance);
					if (b[k] < 0.0f)
						outside = std::max(outside, distance);
				}
				const float frustum = std::min({px - frustumLeft, frustumRight - px, py - frustumTop, frustumBottom - py});
				if (frustum < 0.0f)
					continue;
				const float z = b[0] * screen[0][2] + b[1] * screen[1][2] + b[2] * screen[2][2];
				const size_t at = static_cast<size_t>(y) * width + static_cast<size_t>(x);
				if (outside > 0.0f)
				{
					if (outside <= edgeTie && z <= 1.0f)
						nearMissZ[at] = std::min(nearMissZ[at], z);
					continue;
				}
				if (z < 0.0f || z > 1.0f)
					continue;
				const float w = 1.0f / (b[0] * screen[0][3] + b[1] * screen[1][3] + b[2] * screen[2][3]);
				fragments.push_back({static_cast<uint32_t>(at), static_cast<uint32_t>(t), z, w, std::min(closest, frustum), b});
			}
	}
	std::stable_sort(fragments.begin(), fragments.end(), [](const Fragment &a, const Fragment &b) {
		return a.at != b.at ? a.at < b.at : a.z < b.z;
	});
	const auto shade = [&](size_t t, const std::array<float, 3> &b) {
		std::array<float, 3> perspective;
		float sum = 0.0f;
		for (unsigned k = 0; k < 3; ++k)
		{
			perspective[k] = b[k] / vertices[indices[t + k]].position[3];
			sum += perspective[k];
		}
		for (auto &value : perspective)
			value /= sum;
		StageInput input;
		for (unsigned k = 0; k < 3; ++k)
		{
			const auto &vertex = vertices[indices[t + k]];
			for (unsigned i = 0; i < 4; ++i)
			{
				for (unsigned c = 0; c < 8; ++c)
					input.texcoords[c][i] += perspective[k] * vertex.texcoords[c][i];
				for (unsigned c = 0; c < 2; ++c)
					input.registers[c][i] += perspective[k] * vertex.colors[c][i];
			}
		}
		return execute(ps, input, psConstants, sample).color;
	};
	const bool alphaTest = psConstants.alpha[0] != 0.0f;
	const auto marginal = [&](float alpha) { return alphaTest && std::fabs(alpha - psConstants.alpha[1]) <= alphaTie; };
	std::vector<uint8_t> resolved(nearMissZ.size(), 0);
	for (size_t first = 0; first < fragments.size();)
	{
		const size_t at = fragments[first].at;
		resolved[at] = 1;
		size_t end = first;
		while (end < fragments.size() && fragments[end].at == at)
			++end;
		bool alphaAmbiguous = false;
		bool frontDoubtful = false;
		size_t visible = end;
		Vec4 color{};
		for (size_t i = first; i < end; ++i)
		{
			color = shade(fragments[i].triangle, fragments[i].weights);
			alphaAmbiguous = alphaAmbiguous || marginal(color[3]);
			if (!alphaTest || color[3] >= psConstants.alpha[1])
			{
				visible = i;
				break;
			}
			frontDoubtful = frontDoubtful || std::fabs(color[3] - psConstants.alpha[1]) <= 0.02f;
		}
		first = end;
		if (visible == end)
		{
			if (alphaAmbiguous || nearMissZ[at] < std::numeric_limits<float>::infinity())
			{
				frame.routes[at] = 2;
				++(alphaAmbiguous ? frame.alphaTies : frame.edgeTies);
			}
			continue;
		}
		const auto &front = fragments[visible];
		const bool hasNext = visible + 1 < end;
		const float nextZ = hasNext ? fragments[visible + 1].z : std::numeric_limits<float>::infinity();
		const float nextW = hasNext ? fragments[visible + 1].w : std::numeric_limits<float>::infinity();
		if (hasNext && (nextZ - front.z <= depthTie || std::fabs(nextW - front.w) <= 0.00001f * front.w))
		{
			frame.routes[at] = 2;
			++frame.depthTies;
		}
		else if (alphaAmbiguous)
		{
			frame.routes[at] = 2;
			++frame.alphaTies;
		}
		else if (front.edge <= edgeTie || nearMissZ[at] <= front.z + depthTie)
		{
			frame.routes[at] = 2;
			++frame.edgeTies;
		}
		std::copy(color.begin(), color.end(), frame.rgba.begin() + static_cast<std::ptrdiff_t>(at * 4));
		const bool judged = front.edge > 0.75f && nextW - front.w > 0.002f * front.w && !frontDoubtful &&
			nearMissZ[at] > front.z &&
			(!alphaTest || std::fabs(color[3] - psConstants.alpha[1]) > 0.02f);
		bool steady = judged;
		const auto &screen = screens[front.triangle / 3];
		const float area = areas[front.triangle / 3];
		for (unsigned probe = 0; probe < 4 && steady; ++probe)
		{
			const float shift = probe & 1u ? -jitter : jitter;
			std::array<float, 3> moved = front.weights;
			for (unsigned k = 0; k < 3; ++k)
			{
				const auto &p0 = screen[(k + 1) % 3];
				const auto &p1 = screen[(k + 2) % 3];
				moved[k] += shift * (probe < 2 ? -(p1[1] - p0[1]) / area : (p1[0] - p0[0]) / area);
			}
			const auto other = shade(front.triangle, moved);
			for (unsigned channel = 0; channel < 4; ++channel)
				steady = steady && std::fabs(other[channel] - color[channel]) <= 1.0f / 255.0f;
		}
		frame.reliable[at] = steady ? 1 : 2;
		if (judged && !steady)
			++frame.unstable;
	}
	for (size_t at = 0; at < resolved.size(); ++at)
		if (!resolved[at] && nearMissZ[at] < std::numeric_limits<float>::infinity())
		{
			frame.routes[at] = 2;
			++frame.edgeTies;
		}
	return frame;
}

}
