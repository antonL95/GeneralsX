#include "RenderDevice.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Spirv.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

using Pixel = std::array<std::uint8_t, 4>;
using Sample = std::array<double, 4>;
using Taps = std::array<std::array<float, 2>, RetailShader::postQuadTaps>;

struct Image
{
	std::uint32_t width;
	std::uint32_t height;
	std::vector<Pixel> pixels;

	const Pixel &At(std::uint32_t x, std::uint32_t y) const { return pixels[y * width + x]; }
};

Sample Sample_Linear(const Image &image, double u, double v)
{
	const double x = std::clamp(u * image.width - 0.5, 0.0, double(image.width - 1));
	const double y = std::clamp(v * image.height - 0.5, 0.0, double(image.height - 1));
	const auto x0 = static_cast<std::uint32_t>(x);
	const auto y0 = static_cast<std::uint32_t>(y);
	const auto x1 = std::min(x0 + 1, image.width - 1);
	const auto y1 = std::min(y0 + 1, image.height - 1);
	Sample result{};
	for (std::size_t channel = 0; channel < result.size(); ++channel)
	{
		const double top = std::lerp(double(image.At(x0, y0)[channel]), double(image.At(x1, y0)[channel]), x - x0);
		const double bottom = std::lerp(double(image.At(x0, y1)[channel]), double(image.At(x1, y1)[channel]), x - x0);
		result[channel] = std::lerp(top, bottom, y - y0);
	}
	return result;
}

template<typename Oracle>
void Expect_Unorm8(const char *pass, const Image &image, Oracle expected)
{
	SCOPED_TRACE(pass);
	ASSERT_EQ(image.pixels.size(), std::size_t(image.width) * image.height);
	for (std::uint32_t y = 0; y < image.height; ++y)
		for (std::uint32_t x = 0; x < image.width; ++x)
		{
			const Sample reference = expected((x + 0.5) / image.width, (y + 0.5) / image.height);
			for (std::size_t channel = 0; channel < reference.size(); ++channel)
			{
				const double ideal = std::clamp(reference[channel], 0.0, 255.0);
				const double actual = image.At(x, y)[channel];
				ASSERT_LE(std::abs(actual - ideal), 1.0)
					<< "BGRA8 channel " << channel << " at " << x << "," << y << ": got " << actual
					<< ", unrounded " << ideal << " (one UNORM8 code)";
			}
		}
}

class RenderPostShader : public testing::Test
{
protected:
	void SetUp() override
	{
		std::string error;
		device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;
		layout = device->Create_Vertex_Layout({});
		ASSERT_TRUE(layout);
		SamplerDesc desc;
		desc.addressU = AddressMode::Clamp;
		desc.addressV = AddressMode::Clamp;
		desc.mipFilter = MipFilter::None;
		sampler = device->Create_Sampler(desc);
		ASSERT_TRUE(sampler);
		postVertex = Compile(RetailShader::postQuadVertex());
		ASSERT_TRUE(postVertex);
	}

	ShaderId Compile(RetailShader::Translation translation)
	{
		std::string error;
		if (translation.spirv.empty())
		{
			auto words = RetailShader::spirvFromGlsl(translation.text, translation.shaderInterface.pixel, error);
			if (!words)
			{
				ADD_FAILURE() << error;
				return {};
			}
			translation.spirv = std::move(*words);
		}
		ShaderDesc desc;
		desc.stage = translation.shaderInterface.pixel ? ShaderStage::Pixel : ShaderStage::Vertex;
		desc.spirv = translation.spirv.data();
		desc.spirvWords = translation.spirv.size();
		desc.floatRegisters = translation.shaderInterface.floatConstantsUsed;
		desc.textureSlotMask = RetailShader::textureSlotMask(translation.shaderInterface);
		const ShaderId shader = device->Create_Shader(desc, &error);
		EXPECT_TRUE(shader) << error;
		return shader;
	}

	PipelineId Make_Pipeline(ShaderId vertex, ShaderId pixel, std::uint32_t samples = 1,
		PixelFormat depth = PixelFormat::Undefined)
	{
		PipelineDesc desc;
		desc.vertexShader = vertex;
		desc.pixelShader = pixel;
		desc.vertexLayout = layout;
		desc.raster.cull = CullMode::None;
		desc.depthStencil.depthTest = depth != PixelFormat::Undefined;
		desc.depthStencil.depthWrite = depth != PixelFormat::Undefined;
		desc.targets.colorCount = 1;
		desc.targets.color[0] = PixelFormat::BGRA8;
		desc.targets.depth = depth;
		desc.targets.samples = samples;
		std::string error;
		const PipelineId pipeline = device->Create_Pipeline(desc, &error);
		EXPECT_TRUE(pipeline) << error;
		return pipeline;
	}

	PipelineId Post_Pipeline(std::string_view name)
	{
		auto shaders = RetailShader::handWrittenShaders();
		const auto shader = std::find_if(shaders.begin(), shaders.end(),
			[name](const auto &candidate) { return candidate.name == name; });
		if (shader == shaders.end())
		{
			ADD_FAILURE() << "Missing post shader " << name;
			return {};
		}
		return Make_Pipeline(postVertex, Compile(std::move(shader->translation)));
	}

	TextureId Target(std::uint32_t size)
	{
		TextureDesc desc;
		desc.width = desc.height = size;
		desc.format = PixelFormat::BGRA8;
		desc.usage = TextureUsage::ColorTarget | TextureUsage::Sampled | TextureUsage::CopySource;
		return device->Create_Texture(desc);
	}

	void Draw_Post(PipelineId pipeline, TextureId target, std::uint32_t size, std::span<const TextureId> sources,
		const Taps &taps = {})
	{
		std::array<std::array<float, 4>, RetailShader::postQuadShiftRegister + 1> constants{};
		for (std::size_t tap = 0; tap < taps.size(); ++tap)
			constants[tap] = {taps[tap][0], taps[tap][1], 0.0f, 0.0f};
		constants[RetailShader::postQuadShiftRegister] = {1.0f / size, 1.0f / size, 0.0f, 0.0f};
		const auto block = device->Allocate_Transient(BufferUsage::Uniform, sizeof(constants));
		ASSERT_TRUE(block);
		std::memcpy(block.cpu, constants.data(), sizeof(constants));
		constexpr RetailShader::UniformLayout pixelLayout{};
		const auto pixelConstants = RetailShader::Constants{}.pack(pixelLayout);
		const auto pixelBlock = device->Allocate_Transient(BufferUsage::Uniform, pixelLayout.bytes());
		ASSERT_TRUE(pixelBlock);
		std::memcpy(pixelBlock.cpu, pixelConstants.data(), pixelConstants.size());

		std::array<TextureBinding, RetailShader::postQuadTaps> bindings{};
		for (std::size_t slot = 0; slot < sources.size(); ++slot)
			bindings[slot] = {sources[slot], sampler};
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::DontCare;
		device->Begin_Pass(pass);
		device->Set_Pipeline(pipeline);
		device->Set_Viewport({0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f});
		device->Set_Uniforms(ShaderStage::Vertex, {block.buffer, block.offset, sizeof(constants)});
		device->Set_Uniforms(ShaderStage::Pixel, {pixelBlock.buffer, pixelBlock.offset, pixelLayout.bytes()});
		device->Set_Textures(ShaderStage::Pixel, 0, bindings.data(), static_cast<std::uint32_t>(sources.size()));
		device->Draw({3});
		device->End_Pass();
	}

	Image Read(TextureId texture, std::uint32_t size)
	{
		const ReadbackId read = device->Read_Texture(texture, {.width = size, .height = size});
		EXPECT_TRUE(read);
		if (!read)
			return {size, size, {}};
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(read))
		{
			if (std::chrono::steady_clock::now() >= deadline)
			{
				ADD_FAILURE() << "Post pass readback timed out";
				return {size, size, {}};
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		Image image{size, size, std::vector<Pixel>(size * size)};
		EXPECT_TRUE(device->Take_Readback(read, image.pixels.data(), size * sizeof(Pixel)));
		return image;
	}

	std::unique_ptr<Device> device;
	VertexLayoutId layout;
	SamplerId sampler;
	ShaderId postVertex;
};

constexpr const char *EdgeVertex = R"(#version 450
void main()
{
	const vec2 corners[4] = vec2[](vec2(-1, -1), vec2(-0.25, -1), vec2(-1, 1), vec2(-0.25, 1));
	gl_Position = vec4(corners[gl_VertexIndex], 0.5, 1);
}
)";

constexpr const char *WhitePixel = R"(#version 450
layout(location = 0) out vec4 colour;
void main()
{
	colour = vec4(1);
}
)";

TEST_F(RenderPostShader, SamplesAResolvedMultisampleEdge)
{
	constexpr std::uint32_t size = 8;
	constexpr std::uint32_t samples = 4;
	if (!(device->Caps().sampleCountMask & samples))
		GTEST_SKIP() << "Requires four samples for the half covered edge";

	RetailShader::Translation edge;
	edge.text = EdgeVertex;
	RetailShader::Translation white;
	white.text = WhitePixel;
	white.shaderInterface.pixel = true;
	TextureDesc color;
	color.width = color.height = size;
	color.samples = samples;
	color.format = PixelFormat::BGRA8;
	color.usage = TextureUsage::ColorTarget;
	const TextureId multisampled = device->Create_Texture(color);
	TextureDesc depth = color;
	depth.format = PixelFormat::Depth32Float;
	depth.usage = TextureUsage::DepthTarget;
	const TextureId depthTarget = device->Create_Texture(depth);
	const TextureId resolve = Target(size);
	const TextureId output = Target(size);
	const PipelineId edgePipeline = Make_Pipeline(Compile(edge), Compile(white), samples, depth.format);
	const PipelineId copy = Post_Pipeline("PostCopy");
	ASSERT_TRUE(multisampled && depthTarget && resolve && output && edgePipeline && copy);

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = multisampled;
	pass.color[0].resolveTarget = resolve;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::DontCare;
	pass.color[0].clearColor[3] = 1.0f;
	pass.depth.texture = depthTarget;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::DontCare;
	pass.depth.clearDepth = 1.0f;
	device->Begin_Pass(pass);
	device->Set_Pipeline(edgePipeline);
	device->Set_Viewport({0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f});
	device->Draw({3});
	device->Draw({3, 1});
	device->End_Pass();
	Draw_Post(copy, output, size, std::array{resolve});
	device->End_Frame();

	const Image resolved = Read(resolve, size);
	const Image copied = Read(output, size);
	ASSERT_EQ(resolved.pixels.size(), size * size);
	ASSERT_EQ(copied.pixels.size(), size * size);
	EXPECT_EQ(copied.pixels, resolved.pixels);
	for (std::uint32_t y = 1; y < size - 1; ++y)
	{
		EXPECT_EQ(copied.At(2, y), (Pixel{255, 255, 255, 255})) << "interior row " << y;
		const Pixel &boundary = copied.At(3, y);
		EXPECT_TRUE(boundary[0] == 127 || boundary[0] == 128) << "half covered row " << y << " got " << int(boundary[0]);
		EXPECT_EQ(boundary, (Pixel{boundary[0], boundary[0], boundary[0], 255}));
		EXPECT_EQ(copied.At(4, y), (Pixel{0, 0, 0, 255})) << "background row " << y;
	}
}

constexpr std::array<double, 4> tapSteps{-1.5, -0.5, 0.5, 1.5};

Sample Blur_Oracle(const Image &image, double u, double v, bool horizontal)
{
	Sample result{};
	for (const double tap : tapSteps)
	{
		const double shift = tap * 1.5 / image.width;
		const Sample value = Sample_Linear(image, u + (horizontal ? shift : 0), v + (horizontal ? 0 : shift));
		for (std::size_t channel = 0; channel < result.size(); ++channel)
			result[channel] += value[channel] / tapSteps.size();
	}
	return result;
}

TEST_F(RenderPostShader, BloomMatchesCpuOracleAtEachPass)
{
	constexpr std::uint32_t size = 32;
	constexpr std::uint32_t bloomSize = size / 4;
	constexpr float blurRadius = 1.5f;
	Image scene{size, size, std::vector<Pixel>(size * size)};
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const bool bright = (x < 12 && y < 16) || (x >= 20 && y >= 24);
			scene.pixels[y * size + x] = bright
				? Pixel{std::uint8_t(222 + y), 248, std::uint8_t(245 + x % 8), std::uint8_t(60 + y)}
				: Pixel{54, std::uint8_t(80 + y), std::uint8_t(103 + x), std::uint8_t(60 + x)};
		}
	TextureDesc input;
	input.width = input.height = size;
	input.format = PixelFormat::BGRA8;
	const TextureId source = device->Create_Texture(input);
	const TextureId extracted = Target(bloomSize);
	const TextureId horizontal = Target(bloomSize);
	const TextureId vertical = Target(bloomSize);
	const TextureId composited = Target(size);
	const PipelineId extract = Post_Pipeline("BloomExtract");
	const PipelineId blur = Post_Pipeline("BloomBlur4Tap");
	const PipelineId composite = Post_Pipeline("BloomCompositeHdr");
	ASSERT_TRUE(source && extracted && horizontal && vertical && composited && extract && blur && composite);

	device->Upload_Texture(source, {.width = size, .height = size}, scene.pixels.data(), size * sizeof(Pixel), 0);
	Taps columns{}, rows{};
	for (std::size_t tap = 0; tap < tapSteps.size(); ++tap)
	{
		const float shift = static_cast<float>(tapSteps[tap]) * blurRadius / bloomSize;
		columns[tap][0] = shift;
		rows[tap][1] = shift;
	}
	device->Begin_Frame();
	Draw_Post(extract, extracted, bloomSize, std::array{source});
	Draw_Post(blur, horizontal, bloomSize, std::array{extracted, extracted, extracted, extracted}, columns);
	Draw_Post(blur, vertical, bloomSize, std::array{horizontal, horizontal, horizontal, horizontal}, rows);
	Draw_Post(composite, composited, size, std::array{source, vertical});
	device->End_Frame();
	EXPECT_EQ(device->Last_Frame_Stats().draws, 4u);

	const Image extraction = Read(extracted, bloomSize);
	const Image horizontalBlur = Read(horizontal, bloomSize);
	const Image verticalBlur = Read(vertical, bloomSize);
	const Image final = Read(composited, size);
	ASSERT_EQ(extraction.pixels.size(), bloomSize * bloomSize);
	ASSERT_EQ(horizontalBlur.pixels.size(), bloomSize * bloomSize);
	ASSERT_EQ(verticalBlur.pixels.size(), bloomSize * bloomSize);
	Expect_Unorm8("bloom extraction", extraction, [&](double u, double v) {
		const Sample s = Sample_Linear(scene, u, v);
		const double luminance = (s[2] * std::bit_cast<float>(0x3e991687u) + s[1] * std::bit_cast<float>(0x3f1645a2u) +
			s[0] * std::bit_cast<float>(0x3de978d5u)) / 255.0;
		const double excess = std::max(0.0, luminance - 0.7f);
		return Sample{s[0] * excess, s[1] * excess, s[2] * excess, 255.0};
	});
	Expect_Unorm8("horizontal bloom blur", horizontalBlur,
		[&](double u, double v) { return Blur_Oracle(extraction, u, v, true); });
	Expect_Unorm8("vertical bloom blur", verticalBlur,
		[&](double u, double v) { return Blur_Oracle(horizontalBlur, u, v, false); });
	Expect_Unorm8("HDR bloom composite", final, [&](double u, double v) {
		Sample s = Sample_Linear(scene, u, v);
		const Sample bloom = Sample_Linear(verticalBlur, u, v);
		for (std::size_t channel = 0; channel < 3; ++channel)
		{
			const double sum = s[channel] + 0.65f * bloom[channel];
			s[channel] = sum * (1.0 - 0.2f * sum / 255.0);
		}
		return s;
	});
}
}
