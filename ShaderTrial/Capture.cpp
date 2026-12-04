#include "Capture.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace ShaderTrial
{
namespace
{

constexpr uint32_t formatArgb = 21;
constexpr uint32_t formatXrgb = 22;
constexpr uint32_t formatR5G6B5 = 23;
constexpr uint32_t formatX1R5G5B5 = 24;
constexpr uint32_t formatA1R5G5B5 = 25;
constexpr uint32_t formatA4R4G4B4 = 26;
constexpr uint32_t formatDxt1 = 0x31545844;
constexpr uint32_t formatDxt2 = 0x32545844;
constexpr uint32_t formatDxt3 = 0x33545844;
constexpr uint32_t formatDxt4 = 0x34545844;
constexpr uint32_t formatDxt5 = 0x35545844;
constexpr size_t maxBytes = 256u * 1024u * 1024u;
constexpr uint32_t fixedMagic = 0x50434646u;
constexpr std::pair<uint32_t, uint32_t> stageSamplerStates[] = {{1, 13}, {2, 14}, {3, 25}, {4, 15}, {5, 16}, {6, 17}, {7, 18}};

class Reader
{
public:
	explicit Reader(std::vector<uint8_t> bytes) : m_bytes(std::move(bytes)) {}

	void read(void *out, size_t size)
	{
		if (size > m_bytes.size() - m_offset)
			throw std::runtime_error("truncated capture");
		std::memcpy(out, m_bytes.data() + m_offset, size);
		m_offset += size;
	}

	uint32_t word()
	{
		uint32_t value;
		read(&value, sizeof(value));
		return value;
	}

	uint32_t count(size_t elementSize)
	{
		const uint32_t value = word();
		if (static_cast<size_t>(value) * elementSize > m_bytes.size() - m_offset)
			throw std::runtime_error("capture count too large");
		return value;
	}

	bool done() const { return m_offset == m_bytes.size(); }

private:
	std::vector<uint8_t> m_bytes;
	size_t m_offset = 0;
};

std::array<uint8_t, 4> expand565(uint16_t value)
{
	const uint8_t r = static_cast<uint8_t>((value >> 11) & 31u), g = static_cast<uint8_t>((value >> 5) & 63u),
		b = static_cast<uint8_t>(value & 31u);
	return {static_cast<uint8_t>(r << 3 | r >> 2), static_cast<uint8_t>(g << 2 | g >> 4),
		static_cast<uint8_t>(b << 3 | b >> 2), 255};
}

void decodeColorBlock(const uint8_t *block, bool opaqueOnly, std::array<std::array<uint8_t, 4>, 16> &out)
{
	const uint16_t c0 = static_cast<uint16_t>(block[0] | block[1] << 8);
	const uint16_t c1 = static_cast<uint16_t>(block[2] | block[3] << 8);
	std::array<std::array<uint8_t, 4>, 4> palette{expand565(c0), expand565(c1)};
	const bool four = opaqueOnly || c0 > c1;
	for (unsigned i = 0; i < 3; ++i)
	{
		const int a = palette[0][i], b = palette[1][i];
		palette[2][i] = static_cast<uint8_t>(four ? (2 * a + b) / 3 : (a + b) / 2);
		palette[3][i] = static_cast<uint8_t>(four ? (a + 2 * b) / 3 : 0);
	}
	palette[2][3] = 255;
	palette[3][3] = four ? 255 : 0;
	const uint32_t bits = uint32_t(block[4]) | uint32_t(block[5]) << 8 | uint32_t(block[6]) << 16 | uint32_t(block[7]) << 24;
	for (unsigned i = 0; i < 16; ++i)
		out[i] = palette[(bits >> (i * 2)) & 3u];
}

Image decode(uint32_t format, uint32_t width, uint32_t height, uint32_t rowBytes, const std::vector<uint8_t> &data)
{
	Image image;
	image.width = width;
	image.height = height;
	image.format = format;
	image.rgba.assign(static_cast<size_t>(width) * height * 4, 0);
	const auto put = [&](uint32_t x, uint32_t y, const std::array<uint8_t, 4> &color) {
		if (x < width && y < height)
			std::memcpy(&image.rgba[(static_cast<size_t>(y) * width + x) * 4], color.data(), 4);
	};
	if (format == formatDxt1 || format == formatDxt2 || format == formatDxt3 || format == formatDxt4 || format == formatDxt5)
	{
		const size_t blockSize = format == formatDxt1 ? 8 : 16;
		for (uint32_t by = 0; by < (height + 3) / 4; ++by)
			for (uint32_t bx = 0; bx < (width + 3) / 4; ++bx)
			{
				const uint8_t *block = &data[by * rowBytes + bx * blockSize];
				std::array<std::array<uint8_t, 4>, 16> texels;
				decodeColorBlock(block + blockSize - 8, format != formatDxt1, texels);
				if (format == formatDxt2 || format == formatDxt3)
					for (unsigned i = 0; i < 16; ++i)
					{
						const uint8_t nibble = (block[i / 2] >> ((i % 2) * 4)) & 15u;
						texels[i][3] = static_cast<uint8_t>(nibble * 17);
					}
				else if (format == formatDxt4 || format == formatDxt5)
				{
					std::array<int, 8> alpha{block[0], block[1]};
					for (int i = 2; i < 8; ++i)
						alpha[i] = alpha[0] > alpha[1] ? ((8 - i) * alpha[0] + (i - 1) * alpha[1]) / 7 :
							i < 6 ? ((6 - i) * alpha[0] + (i - 1) * alpha[1]) / 5 : i == 6 ? 0 : 255;
					uint64_t bits = 0;
					for (int i = 0; i < 6; ++i)
						bits |= uint64_t(block[2 + i]) << (8 * i);
					for (unsigned i = 0; i < 16; ++i)
						texels[i][3] = static_cast<uint8_t>(alpha[(bits >> (3 * i)) & 7u]);
				}
				for (unsigned i = 0; i < 16; ++i)
					put(bx * 4 + i % 4, by * 4 + i / 4, texels[i]);
			}
		return image;
	}
	for (uint32_t y = 0; y < height; ++y)
		for (uint32_t x = 0; x < width; ++x)
		{
			const uint8_t *texel = &data[y * rowBytes + x * (format == formatArgb || format == formatXrgb ? 4 : 2)];
			if (format == formatArgb || format == formatXrgb)
				put(x, y, {texel[2], texel[1], texel[0], format == formatArgb ? texel[3] : uint8_t(255)});
			else
			{
				const uint16_t v = static_cast<uint16_t>(texel[0] | texel[1] << 8);
				if (format == formatR5G6B5)
					put(x, y, expand565(v));
				else if (format == formatA4R4G4B4)
					put(x, y, {static_cast<uint8_t>(((v >> 8) & 15u) * 17), static_cast<uint8_t>(((v >> 4) & 15u) * 17),
						static_cast<uint8_t>((v & 15u) * 17), static_cast<uint8_t>(((v >> 12) & 15u) * 17)});
				else
				{
					const auto five = [](unsigned c) { return static_cast<uint8_t>(c << 3 | c >> 2); };
					put(x, y, {five((v >> 10) & 31u), five((v >> 5) & 31u), five(v & 31u),
						format == formatA1R5G5B5 && !(v & 0x8000u) ? uint8_t(0) : uint8_t(255)});
				}
			}
		}
	return image;
}

void readImage(Reader &in, CapturedSampler &sampler, bool withDepth)
{
	const uint32_t format = in.word();
	if (!format)
		sampler.substituted = true;
	else
	{
		const uint32_t width = in.word(), height = in.word();
		const uint32_t depth = withDepth ? in.word() : 0;
		const uint32_t rowBytes = in.word(), rows = in.word();
		if (!width || !height || width > 8192 || height > 8192 || depth > 512)
			throw std::runtime_error("unexpected texture size");
		if (static_cast<uint64_t>(rowBytes) * rows > maxBytes)
			throw std::runtime_error("texture too large");
		std::vector<uint8_t> data(static_cast<size_t>(rowBytes) * rows);
		in.read(data.data(), data.size());
		const bool block = format == formatDxt1 || format == formatDxt2 || format == formatDxt3 ||
			format == formatDxt4 || format == formatDxt5;
		const uint32_t needRows = block ? (height + 3) / 4 : height;
		const uint32_t needBytes = block ? (width + 3) / 4 * (format == formatDxt1 ? 8u : 16u) :
			width * (format == formatArgb || format == formatXrgb ? 4u : 2u);
		const uint32_t slices = std::max(depth, 1u);
		if (rows != needRows * slices || rowBytes != needBytes)
			throw std::runtime_error("texture rows do not match its format");
		sampler.image = decode(format, width, height * slices, rowBytes, data);
		sampler.image.height = height;
		sampler.image.depth = slices;
		sampler.image.volume = depth > 1;
	}
}

std::vector<uint8_t> readFile(const std::string &path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
		throw std::runtime_error("cannot open " + path);
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	if (bytes.size() > maxBytes)
		throw std::runtime_error("capture too large");
	return bytes;
}

void readFloats(Reader &in, float *out, size_t count)
{
	in.read(out, count * sizeof(float));
}

std::vector<uint32_t> triangleList(uint32_t primitive, const std::vector<uint32_t> &indices)
{
	constexpr uint32_t list = 4, strip = 5, fan = 6;
	std::vector<uint32_t> result;
	if (primitive == list)
		return indices;
	for (size_t i = 2; i < indices.size(); ++i)
	{
		if (primitive == strip)
		{
			if (i % 2 == 0)
				result.insert(result.end(), {indices[i - 2], indices[i - 1], indices[i]});
			else
				result.insert(result.end(), {indices[i - 1], indices[i - 2], indices[i]});
		}
		else if (primitive == fan)
			result.insert(result.end(), {indices[0], indices[i - 1], indices[i]});
		else
			throw std::runtime_error("primitive type " + std::to_string(primitive) + " is not drawn by the trial");
	}
	return result;
}

}

namespace
{

constexpr uint32_t declFloat2 = 1, declFloat3 = 2, declFloat4 = 3, declColor = 4;
constexpr uint32_t usagePosition = 0, usageNormal = 3, usageTexcoord = 5, usageTangent = 6, usageBinormal = 7,
	usageColor = 10;

struct DeclaredElement
{
	uint32_t offset;
	uint32_t type;
	size_t target;
	uint32_t size;
};

DeclaredElement declaredTarget(uint32_t usage, uint32_t index, uint32_t type, uint32_t offset)
{
	const auto floats = [&](size_t target, uint32_t count) {
		if (type > declFloat4)
			throw std::runtime_error("vertex element type " + std::to_string(type) + " is not read by the trial");
		return DeclaredElement{offset, type, target, std::min(type + 1u, count) * 4u};
	};
	if (usage == usagePosition && index == 0)
		return floats(offsetof(CapturedVertex, position), 3);
	if (usage == usageNormal && index == 0)
		return floats(offsetof(CapturedVertex, normal), 3);
	if (usage == usageTangent && index == 0)
		return floats(offsetof(CapturedVertex, tangent), 3);
	if (usage == usageBinormal && index == 0)
		return floats(offsetof(CapturedVertex, bitangent), 3);
	if (usage == usageTexcoord && index < 2)
		return floats(index ? offsetof(CapturedVertex, uv1) : offsetof(CapturedVertex, uv), 2);
	if (usage == usageColor && index == 0 && type == declColor)
		return {offset, type, offsetof(CapturedVertex, color), 4u};
	throw std::runtime_error("vertex element usage " + std::to_string(usage) + " index " + std::to_string(index) +
		" is not read by the trial");
}

void readDeclaredVertices(Reader &in, std::vector<CapturedVertex> &vertices)
{
	std::vector<DeclaredElement> elements;
	const uint32_t elementCount = in.count(20);
	for (uint32_t i = 0; i < elementCount; ++i)
	{
		const uint32_t stream = in.word();
		const uint32_t offset = in.word();
		const uint32_t type = in.word();
		const uint32_t usage = in.word();
		const uint32_t index = in.word();
		if (stream != 0)
			throw std::runtime_error("vertex stream " + std::to_string(stream) + " is not read by the trial");
		elements.push_back(declaredTarget(usage, index, type, offset));
	}
	const uint32_t stride = in.word();
	for (const auto &element : elements)
		if (!stride || element.offset + element.size > stride)
			throw std::runtime_error("vertex element outside the stride");
	const uint32_t count = in.count(stride);
	std::vector<uint8_t> bytes(static_cast<size_t>(count) * stride);
	in.read(bytes.data(), bytes.size());
	vertices.assign(count, CapturedVertex{});
	for (uint32_t i = 0; i < count; ++i)
		for (const auto &element : elements)
			std::memcpy(reinterpret_cast<uint8_t *>(&vertices[i]) + element.target, bytes.data() + i * stride + element.offset,
				element.size);
}

}

std::optional<Capture> readCapture(const std::string &path, std::string &error)
{
	try
	{
		Reader in(readFile(path));
		if (in.word() != 0x43584652u)
			throw std::runtime_error("not a capture");
		const uint32_t version = in.word();
		if (version < 1u || version > 3u)
			throw std::runtime_error("capture version " + std::to_string(version) + " is not read by the trial");
		Capture capture;
		for (auto *tokens : {&capture.vs, &capture.ps})
		{
			tokens->resize(in.count(4));
			in.read(tokens->data(), tokens->size() * 4);
		}
		in.read(capture.vsFloats.data(), sizeof(capture.vsFloats));
		in.read(capture.vsBooleans.data(), sizeof(capture.vsBooleans));
		in.read(capture.psFloats.data(), sizeof(capture.psFloats));
		capture.viewportWidth = in.word();
		capture.viewportHeight = in.word();
		capture.alphaTest = in.word();
		capture.alphaRef = in.word();
		capture.alphaBlend = in.word();
		capture.srcBlend = in.word();
		capture.dstBlend = in.word();
		capture.twoSided = in.word();
		if (version == 1u)
		{
			if (in.word() != sizeof(CapturedVertex))
				throw std::runtime_error("unexpected vertex stride");
			capture.vertices.resize(in.count(sizeof(CapturedVertex)));
			in.read(capture.vertices.data(), capture.vertices.size() * sizeof(CapturedVertex));
		}
		else
			readDeclaredVertices(in, capture.vertices);
		capture.indices.resize(in.count(4));
		in.read(capture.indices.data(), capture.indices.size() * 4);
		for (const auto index : capture.indices)
			if (index >= capture.vertices.size())
				throw std::runtime_error("index outside vertex range");
		const uint32_t samplers = in.count(12);
		for (uint32_t i = 0; i < samplers; ++i)
		{
			CapturedSampler sampler;
			sampler.slot = in.word();
			const uint32_t states = in.count(8);
			for (uint32_t j = 0; j < states; ++j)
			{
				const uint32_t state = in.word();
				sampler.states.emplace_back(state, in.word());
			}
			readImage(in, sampler, version >= 3u);
			capture.samplers.push_back(std::move(sampler));
		}
		capture.label.resize(in.count(1));
		in.read(capture.label.data(), capture.label.size());
		if (!in.done())
			throw std::runtime_error("unexpected data after capture");
		return capture;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

bool isFixedCapture(const std::string &path)
{
	std::ifstream file(path, std::ios::binary);
	uint32_t magic = 0;
	file.read(reinterpret_cast<char *>(&magic), sizeof(magic));
	return file && magic == fixedMagic;
}

std::optional<FixedCapture> readFixedCapture(const std::string &path, std::string &error)
{
	try
	{
		Reader in(readFile(path));
		if (in.word() != fixedMagic || in.word() != 1u)
			throw std::runtime_error("not a version 1 fixed function capture");
		FixedCapture capture;
		capture.label.resize(in.count(1));
		in.read(capture.label.data(), capture.label.size());
		capture.primitive = in.word();
		capture.fvf = in.word();
		const uint32_t fileStride = in.word();
		auto &state = capture.state;
		const auto elements = RetailShader::fvfElements(capture.fvf, capture.stride, error);
		if (!elements)
			throw std::runtime_error(error);
		if (capture.stride != fileStride || !capture.stride)
			throw std::runtime_error("vertex stride does not match the format");
		state.elements = *elements;
		const uint32_t vertexCount = in.count(capture.stride);
		capture.vertices.resize(static_cast<size_t>(vertexCount) * capture.stride);
		in.read(capture.vertices.data(), capture.vertices.size());
		std::vector<uint32_t> indices(in.count(4));
		in.read(indices.data(), indices.size() * 4);
		for (const auto index : indices)
			if (index >= vertexCount)
				throw std::runtime_error("index outside vertex range");
		capture.indices = triangleList(capture.primitive, indices);
		in.read(state.render.data(), sizeof(state.render));
		for (auto &stage : state.stage)
			in.read(stage.data(), sizeof(stage));
		readFloats(in, &state.world[0][0], 16);
		readFloats(in, &state.view[0][0], 16);
		readFloats(in, &state.projection[0][0], 16);
		for (auto &matrix : state.texture)
			readFloats(in, &matrix[0][0], 16);
		readFloats(in, &state.material[0][0], 16);
		readFloats(in, &state.materialPower, 1);
		const uint32_t lights = in.count(29 * 4);
		for (uint32_t i = 0; i < lights; ++i)
		{
			RetailShader::FixedLightState light;
			in.word();
			light.type = in.word();
			readFloats(in, light.diffuse, 4);
			readFloats(in, light.specular, 4);
			readFloats(in, light.ambient, 4);
			readFloats(in, light.position, 3);
			readFloats(in, light.direction, 3);
			readFloats(in, &light.range, 1);
			readFloats(in, &light.falloff, 1);
			readFloats(in, light.attenuation, 3);
			readFloats(in, &light.theta, 1);
			readFloats(in, &light.phi, 1);
			state.lights.push_back(light);
		}
		for (auto &value : state.viewport)
			value = float(in.word());
		float depthRange[2];
		readFloats(in, depthRange, 2);
		capture.ps.resize(in.count(4));
		in.read(capture.ps.data(), capture.ps.size() * 4);
		if (!capture.ps.empty())
			in.read(capture.psConstants.data(), sizeof(capture.psConstants));
		for (uint32_t stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		{
			const uint32_t kind = in.word();
			if (kind > uint32_t(RetailShader::TextureKind::Volume))
				throw std::runtime_error("unknown texture kind");
			state.textures[stage] = static_cast<RetailShader::TextureKind>(kind);
			CapturedSampler sampler;
			sampler.slot = stage;
			for (const auto &[samplerState, stageState] : stageSamplerStates)
				sampler.states.emplace_back(samplerState, state.stage[stage][stageState]);
			readImage(in, sampler, false);
			capture.samplers.push_back(std::move(sampler));
		}
		state.points = capture.primitive == 1;
		if (!in.done())
			throw std::runtime_error("unexpected data after capture");
		return capture;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

}
