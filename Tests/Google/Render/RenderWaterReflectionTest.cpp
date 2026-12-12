#include "RetailWaterReflectionPass.h"
#include "RetailWaterReflectionScene.h"
#include "RetailShader/Spirv.h"

#include "RenderInstanceBatches.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <string>
#include <thread>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

constexpr std::uint32_t size = 8;
constexpr std::uint32_t left = 1;
constexpr std::uint32_t right = 5;
constexpr std::uint32_t top = 3;
constexpr std::uint32_t bottom = 7;

using Pixel = std::array<std::uint8_t, 4>;
using Chart = std::array<Pixel, size * size>;

constexpr Pixel white{255, 255, 255, 255};

constexpr float Clip_Edge(std::uint32_t edge)
{
	return 2.0f * edge / size - 1.0f;
}

void Read_Chart(Device &device, TextureId texture, Chart &pixels)
{
	const ReadbackId read = device.Read_Texture(texture, {.width = size, .height = size});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Reflection readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device.Take_Readback(read, pixels.data(), size * sizeof(Pixel)));
}

class RenderWaterReflection : public testing::Test
{
protected:
	void SetUp() override
	{
		std::string error;
		auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;

		Chart sourcePixels{};
		for (std::uint32_t y = 0; y < size; ++y)
			for (std::uint32_t x = 0; x < size; ++x)
				sourcePixels[y * size + x] = {std::uint8_t(19 + 8 * x), std::uint8_t(7 + 16 * y),
					std::uint8_t(11 + 4 * x + 8 * y), 191};

		TextureDesc sourceDesc;
		sourceDesc.format = PixelFormat::BGRA8;
		sourceDesc.width = sourceDesc.height = size;
		const TextureId source = device->Create_Texture(sourceDesc);
		ASSERT_TRUE(source);
		const TextureRegion region{.width = size, .height = size};
		device->Upload_Texture(source, region, sourcePixels.data(), size * sizeof(Pixel), 0);

		RetailFX::RetailWaterReflectionPass reflection(*device);
		device->Begin_Frame();
		const TextureId reflected = reflection.Draw(source, size, size,
			{Clip_Edge(left), Clip_Edge(top), Clip_Edge(right), Clip_Edge(bottom)}, error);
		device->End_Frame();
		ASSERT_TRUE(reflected) << error;
		ASSERT_EQ(device->Last_Frame_Stats().draws, 1u);

		Read_Chart(*device, reflected, m_pixels);
	}

	const Pixel &At(std::uint32_t x, std::uint32_t y) const { return m_pixels[y * size + x]; }

private:
	Chart m_pixels{};
};

TEST_F(RenderWaterReflection, FitsTheClipRectangleAndClearsOutsideWhite)
{
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const bool inside = left <= x && x < right && top <= y && y < bottom;
			if (inside)
				EXPECT_EQ(At(x, y)[3], 191) << x << "," << y;
			else
				EXPECT_EQ(At(x, y), white) << x << "," << y;
		}
}

TEST_F(RenderWaterReflection, ReversesVOnce)
{
	EXPECT_EQ(At(left, top)[1], 111);
	EXPECT_EQ(At(left, bottom - 1)[1], 15);
}

TEST_F(RenderWaterReflection, LinearlyFiltersBetweenSourceTexels)
{
	EXPECT_EQ(At(left, top)[0], 23);
	EXPECT_EQ(At(left + 1, top)[0], 39);
	EXPECT_EQ(At(right - 1, top)[0], 71);
}

constexpr RetailFX::ReflectionCamera camera{
	.cameraToWorld = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 3}}},
	.viewPlane = {-1, -1, 1, 1},
	.nearDistance = 0.25f,
	.farDistance = 10.0f};
constexpr std::array<float, 4> sceneBounds{-0.5f, -1.0f, 0.5f, 1.0f};

std::array<float, 4> Project(const RetailFX::ReflectedSceneView &view, const std::array<float, 4> &world)
{
	std::array<float, 4> cameraPoint{0, 0, 0, 1};
	for (std::size_t row = 0; row < view.worldToCamera.size(); ++row)
		cameraPoint[row] = std::inner_product(view.worldToCamera[row].begin(), view.worldToCamera[row].end(), world.begin(), 0.0f);
	std::array<float, 4> projected{};
	for (std::size_t row = 0; row < projected.size(); ++row)
		projected[row] = std::inner_product(view.projection[row].begin(), view.projection[row].end(), cameraPoint.begin(), 0.0f);
	return projected;
}

TEST(RenderWaterReflectionScene, CropsTheMirrorViewAndClipsAtTheAuthoredHeight)
{
	const auto view = RetailFX::Make_Reflected_Scene_View(camera, 1.0f, sceneBounds, FrontFace::CounterClockwise);
	ASSERT_TRUE(view);
	EXPECT_EQ(view->frontFace, FrontFace::Clockwise);
	const auto edge = Project(*view, {1, 0, 1, 1});
	EXPECT_FLOAT_EQ(edge[0], edge[3]);
	EXPECT_FLOAT_EQ(edge[2], 0);
	EXPECT_GT(Project(*view, {0, 0, 2, 1})[2], 0.0f);
	EXPECT_LT(Project(*view, {0, 0, 0, 1})[2], 0.0f);
}

TEST(RenderWaterReflectionScene, UsesOnlyTheCurrentFramesMatchingReflection)
{
	RetailFX::WaterReflectionFrame reflection;
	reflection.Begin();
	reflection.Set(1.0f, TextureId{7});
	EXPECT_EQ(reflection.For_Plane(1.0f).value, 7u);
	EXPECT_FALSE(reflection.For_Plane(2.0f));

	reflection.Begin();
	EXPECT_FALSE(reflection.For_Plane(1.0f));
	reflection.Set(1.0f, {});
	EXPECT_FALSE(reflection.For_Plane(1.0f));
}

ShaderId Make_Chart_Shader(Device &device, const char *source, ShaderStage stage)
{
	std::string error;
	const bool pixel = stage == ShaderStage::Pixel;
	const auto words = RetailShader::spirvFromGlsl(source, pixel, error);
	EXPECT_TRUE(words) << error;
	if (!words)
		return {};
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words->data();
	desc.spirvWords = words->size();
	desc.floatRegisters = pixel ? 0u : 6u;
	const ShaderId shader = device.Create_Shader(desc, &error);
	EXPECT_TRUE(shader) << error;
	return shader;
}

TEST(RenderWaterReflectionScene, DrawsAboveWaterAndRejectsBelowWater)
{
	constexpr const char *vertexSource = R"(#version 450
layout(std140, set = 0, binding = 0) uniform Vertices { vec4 positions[6]; } vertices;
void main() { gl_Position = vertices.positions[gl_VertexIndex]; }
)";
	constexpr const char *pixelSource = R"(#version 450
layout(location = 0) out vec4 colour;
void main() { colour = vec4(1, 0, 0, 1); }
)";
	constexpr std::array<std::array<float, 4>, 6> world{{
		{-1.35f, -1.95f, 2, 1}, {-0.9f, 1.95f, 2, 1}, {-0.45f, -1.95f, 2, 1},
		{0.15f, -0.65f, 0, 1}, {0.3f, 0.65f, 0, 1}, {0.45f, -0.65f, 0, 1}}};

	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	const ShaderId vertex = Make_Chart_Shader(*device, vertexSource, ShaderStage::Vertex);
	const ShaderId pixel = Make_Chart_Shader(*device, pixelSource, ShaderStage::Pixel);
	const VertexLayoutId layout = device->Create_Vertex_Layout({});
	ASSERT_TRUE(vertex && pixel && layout);

	RetailFX::RetailWaterReflectionScene scene(*device);
	device->Begin_Frame();
	const TextureId reflection = scene.Draw(camera, 1.0f, sceneBounds, FrontFace::CounterClockwise, size, size,
		[&](const RetailFX::ReflectedSceneView &view, PixelFormat depthFormat) {
			PipelineDesc desc;
			desc.vertexShader = vertex;
			desc.pixelShader = pixel;
			desc.vertexLayout = layout;
			desc.raster.cull = CullMode::Back;
			desc.raster.frontFace = view.frontFace;
			desc.targets.colorCount = 1;
			desc.targets.color[0] = PixelFormat::BGRA8;
			desc.targets.depth = depthFormat;
			const PipelineId pipeline = device->Create_Pipeline(desc, &error);
			std::array<std::array<float, 4>, world.size()> clip{};
			for (std::size_t i = 0; i < world.size(); ++i)
				clip[i] = Project(view, world[i]);
			const auto uniform = device->Allocate_Transient(BufferUsage::Uniform, sizeof(clip));
			if (!pipeline || !uniform)
				return false;
			std::memcpy(uniform.cpu, clip.data(), sizeof(clip));
			device->Set_Pipeline(pipeline);
			device->Set_Uniforms(ShaderStage::Vertex, {uniform.buffer, uniform.offset, sizeof(clip)});
			device->Draw({6});
			return true;
		});
	device->End_Frame();
	ASSERT_TRUE(reflection) << error;
	EXPECT_EQ(device->Last_Frame_Stats().draws, 1u);
	Chart pixels{};
	Read_Chart(*device, reflection, pixels);
	EXPECT_EQ(pixels[4 * size + 2], (Pixel{0, 0, 255, 255}));
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = size / 2; x < size; ++x)
			EXPECT_EQ(pixels[y * size + x], white) << x << "," << y;
}

Chart Draw_Instanced_Reflection(bool flipFrontFace, std::uint32_t &instances, std::uint32_t &draws)
{
	constexpr const char *vertexSource = R"(#version 450
layout(std430, set = 0, binding = 37) readonly buffer InstanceRecords { vec4 records[]; };
void main() { gl_Position = records[3 * gl_InstanceIndex + gl_VertexIndex]; }
)";
	constexpr const char *pixelSource = R"(#version 450
layout(location = 0) out vec4 colour;
void main() { colour = vec4(1, 0, 0, 1); }
)";
	constexpr std::array<std::array<float, 4>, 6> world{{
		{-1.35f, -1.95f, 2, 1}, {-0.9f, 1.95f, 2, 1}, {-0.45f, -1.95f, 2, 1},
		{0.15f, -0.65f, 0, 1}, {0.3f, 0.65f, 0, 1}, {0.45f, -0.65f, 0, 1}}};

	Chart pixels{};
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	EXPECT_TRUE(device) << error;
	const ShaderId vertex = Make_Chart_Shader(*device, vertexSource, ShaderStage::Vertex);
	const ShaderId pixel = Make_Chart_Shader(*device, pixelSource, ShaderStage::Pixel);
	const VertexLayoutId layout = device->Create_Vertex_Layout({});
	const std::array<float, 3> corners{};
	const std::array<std::uint16_t, 3> indices{0, 1, 2};
	StaticMesh mesh;
	mesh.vertices = device->Create_Buffer({BufferUsage::Vertex, sizeof(corners), corners.data()});
	mesh.indices = device->Create_Buffer({BufferUsage::Index, sizeof(indices), indices.data()});
	mesh.indexCount = indices.size();
	EXPECT_TRUE(vertex && pixel && layout && mesh.vertices && mesh.indices);

	RetailFX::RetailWaterReflectionScene scene(*device);
	InstanceBatches batches;
	device->Begin_Frame();
	const TextureId reflection = scene.Draw(camera, 1.0f, sceneBounds, FrontFace::CounterClockwise, size, size,
		[&](const RetailFX::ReflectedSceneView &view, PixelFormat depthFormat) {
			PipelineDesc desc;
			desc.vertexShader = vertex;
			desc.pixelShader = pixel;
			desc.vertexLayout = layout;
			desc.raster.cull = CullMode::Back;
			desc.raster.frontFace = flipFrontFace ? view.frontFace : FrontFace::CounterClockwise;
			desc.targets.colorCount = 1;
			desc.targets.color[0] = PixelFormat::BGRA8;
			desc.targets.depth = depthFormat;
			InstanceDraw draw;
			draw.state.pipeline = device->Create_Pipeline(desc, &error);
			draw.state.viewport = {0, 0, float(size), float(size)};
			draw.mesh = &mesh;
			draw.indexCount = mesh.indexCount;
			for (std::size_t first = 0; first < world.size(); first += 3)
			{
				std::array<std::array<float, 4>, 3> clip{};
				for (std::size_t corner = 0; corner < 3; ++corner)
					clip[corner] = Project(view, world[first + corner]);
				draw.vertexInstance = {clip[0].data(), 12};
				EXPECT_TRUE(batches.Append(draw));
			}
			return batches.Flush(*device, {});
		});
	device->End_Frame();
	EXPECT_TRUE(reflection) << error;
	instances = batches.Counters().instances;
	draws = batches.Counters().draws;
	Read_Chart(*device, reflection, pixels);
	return pixels;
}

TEST(RenderWaterReflectionScene, MirrorReplayClipsBelowTheWater)
{
	std::uint32_t instances = 0, draws = 0;
	const Chart pixels = Draw_Instanced_Reflection(true, instances, draws);
	EXPECT_EQ(instances, 2u);
	EXPECT_EQ(draws, 1u);
	EXPECT_EQ(pixels[4 * size + 2], (Pixel{0, 0, 255, 255}));
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = size / 2; x < size; ++x)
			EXPECT_EQ(pixels[y * size + x], white) << x << "," << y;
}

TEST(RenderWaterReflectionScene, MirrorReplayFlipsTheFrontFace)
{
	std::uint32_t instances = 0, draws = 0;
	const Chart pixels = Draw_Instanced_Reflection(false, instances, draws);
	EXPECT_EQ(draws, 1u);
	for (const Pixel &pixel : pixels)
		EXPECT_EQ(pixel, white);
}

TEST(RenderWaterReflectionScene, TheMirrorFollowsTheCameraInTheSameFrame)
{
	EXPECT_FALSE(RetailFX::Mirror_Can_Be_Reused(true, false, true, false));
	EXPECT_FALSE(RetailFX::Mirror_Can_Be_Reused(true, true, true, false));
	EXPECT_TRUE(RetailFX::Mirror_Can_Be_Reused(false, false, true, false));
	EXPECT_FALSE(RetailFX::Mirror_Can_Be_Reused(false, true, true, false));
	EXPECT_FALSE(RetailFX::Mirror_Can_Be_Reused(false, false, false, false));
	EXPECT_FALSE(RetailFX::Mirror_Can_Be_Reused(false, false, true, true));
}

TEST(RenderWaterReflectionOverlay, SceneClearAlphaFeedsDestAlphaWaterBlend)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = targetDesc.height = size;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);

	const auto vsWords = RetailShader::spirvFromGlsl(R"(#version 450
void main()
{
	vec2 p = vec2((gl_VertexIndex & 1) * 4.0 - 1.0, (gl_VertexIndex >> 1) * 4.0 - 1.0);
	gl_Position = vec4(p, 0.5, 1.0);
}
)", false, error);
	const auto psWords = RetailShader::spirvFromGlsl(R"(#version 450
layout(location = 0) out vec4 colour;
void main()
{
	colour = vec4(0.2, 0.5, 0.8, 1.0);
}
)", true, error);
	ASSERT_TRUE(vsWords && psWords) << error;
	ShaderDesc vsDesc;
	vsDesc.stage = ShaderStage::Vertex;
	vsDesc.spirv = vsWords->data();
	vsDesc.spirvWords = vsWords->size();
	ShaderDesc psDesc;
	psDesc.stage = ShaderStage::Pixel;
	psDesc.spirv = psWords->data();
	psDesc.spirvWords = psWords->size();
	const ShaderId vs = device->Create_Shader(vsDesc, &error);
	const ShaderId ps = device->Create_Shader(psDesc, &error);
	ASSERT_TRUE(vs && ps) << error;

	PipelineDesc pipeDesc;
	pipeDesc.vertexShader = vs;
	pipeDesc.pixelShader = ps;
	pipeDesc.targets.colorCount = 1;
	pipeDesc.targets.color[0] = PixelFormat::BGRA8;
	pipeDesc.raster.cull = CullMode::None;
	pipeDesc.blend[0].enabled = true;
	pipeDesc.blend[0].sourceColor = BlendFactor::DestinationAlpha;
	pipeDesc.blend[0].destinationColor = BlendFactor::InverseDestinationAlpha;
	pipeDesc.blend[0].sourceAlpha = BlendFactor::DestinationAlpha;
	pipeDesc.blend[0].destinationAlpha = BlendFactor::InverseDestinationAlpha;
	pipeDesc.blend[0].writeMask = ColorWriteRed | ColorWriteGreen | ColorWriteBlue;
	const PipelineId pipeline = device->Create_Pipeline(pipeDesc, &error);
	ASSERT_TRUE(pipeline) << error;

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0] = RetailFX::Make_Scene_Color_Attachment(target, {}, 0.75f);
	device->Begin_Pass(pass);
	device->Set_Viewport({0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f});
	device->Set_Pipeline(pipeline);
	device->Draw({3});
	device->End_Pass();
	device->End_Frame();

	Chart pixels{};
	Read_Chart(*device, target, pixels);
	EXPECT_NEAR(pixels[0][0], 153, 3);
	EXPECT_NEAR(pixels[0][1], 96, 3);
	EXPECT_NEAR(pixels[0][2], 38, 3);
}

TEST(RenderWaterReflectionOverlay, ReflectionOverlayDarkensWaterToMatchDxvk)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;

	TextureDesc targetDesc;
	targetDesc.format = PixelFormat::BGRA8;
	targetDesc.width = targetDesc.height = size;
	targetDesc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const TextureId target = device->Create_Texture(targetDesc);
	ASSERT_TRUE(target);

	TextureDesc depthDesc;
	depthDesc.format = device->Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;
	depthDesc.width = depthDesc.height = size;
	depthDesc.usage = TextureUsage::DepthTarget;
	const TextureId depth = device->Create_Texture(depthDesc);
	ASSERT_TRUE(depth);

	TextureDesc reflDesc;
	reflDesc.format = PixelFormat::BGRA8;
	reflDesc.width = reflDesc.height = size;
	const TextureId reflection = device->Create_Texture(reflDesc);
	ASSERT_TRUE(reflection);
	Chart reflPixels{};
	reflPixels.fill({16, 16, 16, 255});
	device->Upload_Texture(reflection, {.width = size, .height = size}, reflPixels.data(), size * sizeof(Pixel), 0);

	const std::array<std::array<float, 3>, 4> positions{{
		{-1.0f, -1.0f, 0.5f},
		{1.0f, -1.0f, 0.5f},
		{1.0f, 1.0f, 0.5f},
		{-1.0f, 1.0f, 0.5f}
	}};
	const std::array<std::uint16_t, 6> indices{0, 1, 2, 0, 2, 3};
	const std::array<float, 16> identity{
		1, 0, 0, 0,
		0, 1, 0, 0,
		0, 0, 1, 0,
		0, 0, 0, 1
	};
	const std::array<float, 16> viewToTexture{
		0.5f, 0.0f, 0.0f, 0.0f,
		0.0f, -0.5f, 0.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 0.0f,
		0.5f, 0.5f, 1.0f, 1.0f
	};

	RetailFX::RetailWaterReflectionOverlay overlay(*device);
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[0] = 27.0f / 255.0f;
	pass.color[0].clearColor[1] = 71.0f / 255.0f;
	pass.color[0].clearColor[2] = 97.0f / 255.0f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.depth.texture = depth;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.stencilLoad = LoadAction::Clear;
	device->Begin_Pass(pass);

	RetailFX::ReflectionOverlayDraw draw;
	draw.reflection = reflection;
	draw.positions = positions;
	draw.indices = indices;
	draw.view = identity;
	draw.projection = identity;
	draw.viewToTexture = viewToTexture;
	draw.strength = {0.0875f, 0.0875f, 0.0875f, 0.35f};
	draw.formats.colorCount = 1;
	draw.formats.color[0] = PixelFormat::BGRA8;
	draw.formats.depth = depthDesc.format;
	draw.viewport = {0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f};
	draw.scissor = {0, 0, size, size};

	const bool ok = overlay.Draw(draw, error);
	device->End_Pass();
	device->End_Frame();

	ASSERT_TRUE(ok) << error;
	Chart pixels{};
	Read_Chart(*device, target, pixels);
	EXPECT_NEAR(pixels[4 * size + 4][0], 65, 2);
	EXPECT_NEAR(pixels[4 * size + 4][1], 48, 2);
	EXPECT_NEAR(pixels[4 * size + 4][2], 18, 2);
}

TEST(RenderWaterReflectionGate, StandingWaterUsesPcaRequiresLayerReflectionSource)
{
	EXPECT_TRUE(RetailFX::Standing_Water_Uses_Pca(true, true, true, true, true));
	EXPECT_FALSE(RetailFX::Standing_Water_Uses_Pca(false, true, true, true, true));
	EXPECT_FALSE(RetailFX::Standing_Water_Uses_Pca(true, false, true, true, true));
	EXPECT_FALSE(RetailFX::Standing_Water_Uses_Pca(true, true, false, true, true));
	EXPECT_FALSE(RetailFX::Standing_Water_Uses_Pca(true, true, true, false, true));
	EXPECT_FALSE(RetailFX::Standing_Water_Uses_Pca(true, true, true, true, false));
}
}
