#include "W3DDevice/GameClient/LayerParticles.h"
#include "W3DDevice/GameClient/LayerParticleMotion.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{

using namespace Render;
using Pixel = std::array<std::uint8_t, 4>;
constexpr std::uint32_t Size = 32;

ParticleMotion::State Motion_Seed(unsigned index)
{
	ParticleMotion::State seed;
	seed.positionSize = {float(index) * 0.1f, 4.0f, 5.0f, 2.0f};
	seed.velocityRate = {0.5f, -0.5f, 1.2f, 0.05f};
	seed.factors = {0.97f, 0.95f, 0.8f + index * 0.006f, float(index) * 112.9f};
	seed.identity = {index + 1, 0, 0, 0};
	return seed;
}

void Update_Motion(Device &device, LayerParticleMotion &motion, std::span<const ParticleMotion::Invocation> invocations,
	std::span<const ParticleMotion::Step> steps)
{
	device.Begin_Frame();
	EXPECT_TRUE(motion.Update(invocations, steps));
	device.End_Frame();
}

TEST(RenderLayerParticleDevice, GpuMotionFollowsTheCpuMotion)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticleMotion motion(*device);
	ASSERT_TRUE(motion.Initialize(error)) << error;
	std::array<ParticleMotion::Invocation, 64> invocations;
	std::array<ParticleMotion::State, 64> expected, actual;
	std::array<float, 64> travelled{};
	for (unsigned index = 0; index < invocations.size(); ++index)
	{
		expected[index] = Motion_Seed(index);
		invocations[index] = {{index, 0, 180, 1}, expected[index]};
	}
	std::vector<ParticleMotion::Step> steps;
	for (unsigned frame = 0; frame < 90; ++frame)
	{
		const float gravity = -0.027f;
		const float dt = static_cast<float>(frame % 5 + 2) / 8.0f;
		const ParticleWindPass wind{0.25f, float(frame) * 0.04f, 0.0f, 0.8f, 0.6f, 4.0f, 60.0f, 0.25f};
		constexpr std::array<float, 3> drift{0.05f, 0.03f, -0.02f};
		constexpr float amplitude = 0.1f, frequency = 50.0f;
		steps.push_back(ParticleMotion::Step::tick(frame, gravity));
		steps.push_back(ParticleMotion::Step::draw(dt, drift[0], drift[1], drift[2], &wind, amplitude, frequency));
		for (unsigned index = 0; index < expected.size(); ++index)
		{
			auto &state = expected[index];
			const auto before = state.positionSize;
			state.velocityRate[2] += gravity;
			for (unsigned axis = 0; axis < 3; ++axis)
			{
				state.velocityRate[axis] *= state.factors[0];
				state.positionSize[axis] += (state.velocityRate[axis] + drift[axis]) * dt;
			}
			if (frame != state.identity[1])
				state.velocityRate[3] *= state.factors[1];
			auto &[x, y, z, size] = state.positionSize;
			float force;
			if (particleWindForce(wind, x, y, z, state.factors[2], dt, force))
			{
				x += wind.cosAngle * force;
				y += wind.sinAngle * force;
				const float phase = state.factors[3] + z * frequency;
				x += (std::cos(phase) + std::sin(phase)) * amplitude * size * dt;
			}
			size += state.velocityRate[3] * dt;
			travelled[index] += std::hypot(x - before[0], y - before[1], z - before[2]);
		}
	}
	Update_Motion(*device, motion, invocations, steps);
	ASSERT_TRUE(motion.Read(actual));
	for (unsigned index = 0; index < actual.size(); ++index)
	{
		const auto &a = actual[index].positionSize;
		const auto &e = expected[index].positionSize;
		EXPECT_LE(std::hypot(a[0] - e[0], a[1] - e[1], a[2] - e[2]), travelled[index] * 0.005f);
	}
}

TEST(RenderLayerParticleDevice, ASavedSystemResumesAtItsAge)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticleMotion continuous(*device), resumed(*device);
	ASSERT_TRUE(continuous.Initialize(error)) << error;
	ASSERT_TRUE(resumed.Initialize(error)) << error;
	const auto step = ParticleMotion::Step::draw(0.7f, 0.1f, 0.0f, 0.02f, nullptr, 0.0f, 0.0f);
	std::array<ParticleMotion::Step, 40> history;
	history.fill(step);
	ParticleMotion::Invocation entry{{0, 0, history.size(), 1}, Motion_Seed(0)};
	Update_Motion(*device, continuous, std::span(&entry, 1), history);
	std::array<ParticleMotion::State, 1> saved, paused, restored, continued;
	ASSERT_TRUE(continuous.Read(saved));

	entry = {{0, 0, 1, 0}, {}};
	const auto stopped = ParticleMotion::Step::draw(0.0f, 1.0f, 1.0f, 1.0f, nullptr, 0.0f, 0.0f);
	Update_Motion(*device, continuous, std::span(&entry, 1), std::span(&stopped, 1));
	ASSERT_TRUE(continuous.Read(paused));
	EXPECT_EQ(std::memcmp(saved.data(), paused.data(), sizeof(saved)), 0);

	entry = {{0, 0, 0, 1}, saved[0]};
	Update_Motion(*device, resumed, std::span(&entry, 1), {});
	ASSERT_TRUE(resumed.Read(restored));
	EXPECT_EQ(std::memcmp(saved.data(), restored.data(), sizeof(saved)), 0);
	entry = {{0, 0, 1, 0}, {}};
	Update_Motion(*device, continuous, std::span(&entry, 1), std::span(&step, 1));
	Update_Motion(*device, resumed, std::span(&entry, 1), std::span(&step, 1));
	ASSERT_TRUE(continuous.Read(continued));
	ASSERT_TRUE(resumed.Read(restored));
	EXPECT_EQ(std::memcmp(continued.data(), restored.data(), sizeof(continued)), 0);
}

ParticleView Sprite_View()
{
	ParticleView view;
	view.viewRows[0] = {1, 0, 0, 0};
	view.viewRows[1] = {0, 1, 0, 0};
	view.viewRows[2] = {0, 0, 1, 0};
	view.projectionRows[0] = {1, 0, 0, 0};
	view.projectionRows[1] = {0, 1, 0, 0};
	view.projectionRows[2] = {0, 0, 1, 0.5f};
	view.projectionRows[3] = {0, 0, 0, 1};
	view.cameraRight = {1, 0, 0, 0};
	view.cameraUp = {0, 1, 0, 0};
	view.boundsExtent = {2, 2, 2, 0};
	return view;
}

void Draw_Sprites(Device &device, LayerParticles &particles, const ParticleView &view,
	std::span<const ParticleRecord> records, const ParticleBatchDesc &desc, std::span<Pixel> pixels,
	std::shared_ptr<const ParticleHeightSamples> heights = {})
{
	std::string error;
	const TextureId target = device.Create_Texture({.format = PixelFormat::BGRA8, .width = Size, .height = Size,
		.usage = TextureUsage::ColorTarget | TextureUsage::CopySource});
	ASSERT_TRUE(target);
	device.Begin_Frame();
	TargetFormats formats;
	formats.color[0] = PixelFormat::BGRA8;
	formats.colorCount = 1;
	particles.Begin(view, formats, {0, 0, Size, Size}, {0, 0, Size, Size});
	ASSERT_TRUE(particles.Set_Height_Samples(std::move(heights)));
	const auto batch = particles.Add(records, desc);
	ASSERT_TRUE(particles.Upload(error)) << error;
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	device.Begin_Pass(pass);
	EXPECT_TRUE(particles.Draw(batch, error)) << error;
	device.End_Pass();
	const auto readback = device.Read_Texture(target, {.width = Size, .height = Size});
	device.End_Frame();
	ASSERT_TRUE(readback);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device.Take_Readback(readback, pixels.data(), Size * sizeof(Pixel)));
	device.Release_Texture(target);
}

TEST(RenderLayerParticleDevice, AlphaParticlesDrawBackToFront)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticles particles(*device);
	const std::array records{
		Pack_Particle_Record({0, 0, 0.25f}, 1, 0, {0, 1, 0, 0.5f}),
		Pack_Particle_Record({0, 0, -0.25f}, 1, 0, {1, 0, 0, 0.5f}),
	};
	std::array<Pixel, Size * Size> pixels{};
	Draw_Sprites(*device, particles, Sprite_View(), records, {.blend = ParticleBlend::Alpha,
		.facing = ParticleFacing::Billboard, .sorted = true}, pixels);
	const auto center = pixels[Size * (Size / 2) + Size / 2];
	EXPECT_EQ(center[0], 0);
	EXPECT_NEAR(center[1], 127, 1);
	EXPECT_NEAR(center[2], 64, 1);
}

TEST(RenderLayerParticleDevice, ParticleOutsideTheViewBoxDrawsNothing)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticles particles(*device);
	auto view = Sprite_View();
	view.boundsCenter = {5, 0, 0, 0};
	const std::array records{Pack_Particle_Record({}, 1, 0, {1, 1, 1, 1})};
	std::array<Pixel, Size * Size> pixels{};
	Draw_Sprites(*device, particles, view, records, {.blend = ParticleBlend::Alpha,
		.facing = ParticleFacing::Billboard}, pixels);
	EXPECT_EQ(pixels[Size * (Size / 2) + Size / 2], Pixel{});
}

TEST(RenderLayerParticleDevice, BillboardAndFlatCornersKeepPointGroupSizeAndUvOrder)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticles particles(*device);
	const std::array<Pixel, 4> texels{{{0, 0, 255, 255}, {0, 255, 0, 255}, {255, 0, 0, 255}, {255, 255, 255, 255}}};
	const auto image = device->Create_Texture({.format = PixelFormat::BGRA8, .width = 2, .height = 2});
	ASSERT_TRUE(image);
	device->Upload_Texture(image, {.width = 2, .height = 2}, texels.data(), 2 * sizeof(Pixel), 0);
	SamplerDesc sampling;
	sampling.addressU = sampling.addressV = AddressMode::Clamp;
	sampling.minFilter = sampling.magFilter = Filter::Nearest;
	sampling.mipFilter = MipFilter::None;
	const auto sampler = device->Create_Sampler(sampling);
	ASSERT_TRUE(sampler);
	constexpr std::array<std::uint8_t, 3> angles{0, 64, 128};
	constexpr std::array<std::uint8_t, 3> billboardTexel{1, 3, 2};
	constexpr std::array<std::uint8_t, 3> flatTexel{0, 1, 3};
	for (const ParticleFacing facing : {ParticleFacing::Billboard, ParticleFacing::Flat})
	{
		for (std::size_t i = 0; i < angles.size(); ++i)
		{
			SCOPED_TRACE(i);
			SCOPED_TRACE(static_cast<int>(facing));
			const std::array records{Pack_Particle_Record({}, 0.5f, angles[i], {1, 1, 1, 1})};
			std::array<Pixel, Size * Size> pixels{};
			Draw_Sprites(*device, particles, Sprite_View(), records, {.texture = image, .sampler = sampler,
				.blend = ParticleBlend::AlphaTest, .facing = facing}, pixels);
			const auto texel = facing == ParticleFacing::Billboard ? billboardTexel[i] : flatTexel[i];
			EXPECT_EQ(pixels[Size * (Size / 2 - 3) + Size / 2 + 2], texels[texel]);
			const auto outer = pixels[Size * (Size / 2) + Size / 2 + 6];
			EXPECT_EQ(outer[3], facing == ParticleFacing::Billboard ? 0 : 255);
		}
	}
	device->Release_Texture(image);
}

TEST(RenderLayerParticleDevice, GroundFadeReadsCurrentTerrainHeight)
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	ASSERT_TRUE(device) << error;
	LayerParticles particles(*device);
	auto view = Sprite_View();
	view.viewRows[1] = {0, 0, 1, 0};
	view.viewRows[2] = {0, 1, 0, 0};
	view.cameraUp = {0, 0, 1, 0};
	const std::array records{Pack_Particle_Record({}, 2, 0, {1, 1, 1, 1})};
	std::array<Pixel, Size * Size> pixels{};
	const ParticleBatchDesc desc{.blend = ParticleBlend::Alpha, .facing = ParticleFacing::Billboard, .groundFade = true};
	const auto height = [](std::uint16_t elevation) {
		const std::array values{elevation};
		return std::make_shared<ParticleHeightSamples>(Build_Particle_Height_Samples({values, 1, 1}, {}, 0, 1, 0.1f));
	};
	const auto upper = Size * 4 + Size / 2;
	const auto lower = Size * 24 + Size / 2;
	Draw_Sprites(*device, particles, view, records, desc, pixels, height(0));
	EXPECT_GT(pixels[upper][0], 80);
	EXPECT_LT(pixels[upper][0], 180);
	EXPECT_EQ(pixels[lower], Pixel{});
	Draw_Sprites(*device, particles, view, records, desc, pixels, height(1));
	EXPECT_EQ(pixels[upper], Pixel{});
}

}
