#include "RenderDevice.h"
#include "W3DDevice/GameClient/W3DLayerTextureState.h"
#include "RenderTextureConvert.h"
#include "RenderTextureDesc.h"
#include "RenderTextureDirtyRect.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
TEST(RenderExternalTexture, BothLegacyHandlesShareTheTargetAndCanBeReplaced)
{
	W3DLayerTextureState textures;
	const int dx8 = 0, dx9 = 0;
	const Render::TextureId original{11}, replacement{19};
	EXPECT_FALSE(textures.Register_External(nullptr, original));
	EXPECT_FALSE(textures.Register_External(&dx8, {}));
	ASSERT_TRUE(textures.Register_External(&dx8, original));
	ASSERT_TRUE(textures.Register_External(&dx9, original));
	EXPECT_EQ(textures.Find_External(&dx8).value, original.value);
	EXPECT_EQ(textures.Find_External(&dx9).value, original.value);
	ASSERT_TRUE(textures.Register_External(&dx8, replacement));
	EXPECT_FALSE(textures.Unregister_External(&dx8, original));
	EXPECT_EQ(textures.Find_External(&dx8).value, replacement.value);
	EXPECT_TRUE(textures.Unregister_External(&dx9, original));
	EXPECT_FALSE(textures.Find_External(&dx9));
	EXPECT_TRUE(textures.Unregister_External(&dx8, replacement));
	EXPECT_FALSE(textures.Find_External(&dx8));
	EXPECT_TRUE(textures.mirrors.empty());
	EXPECT_EQ(textures.totals.created, 0u);
	EXPECT_EQ(textures.totals.released, 0u);
}

using namespace Render;

std::unique_ptr<Device> Make_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

std::vector<std::uint8_t> Read(Device &device, TextureId texture, const TextureRegion &region, std::uint32_t rowBytes,
	std::uint32_t rows)
{
	std::vector<std::uint8_t> pixels(std::size_t(rowBytes) * rows);
	const ReadbackId readback = device.Read_Texture(texture, region);
	EXPECT_TRUE(readback);
	if (!readback)
		return {};
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		if (std::chrono::steady_clock::now() > end)
		{
			ADD_FAILURE() << "readback timed out";
			return {};
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	EXPECT_TRUE(device.Take_Readback(readback, pixels.data(), rowBytes));
	return pixels;
}

std::vector<std::uint8_t> Pattern(std::size_t bytes, std::uint8_t seed)
{
	std::vector<std::uint8_t> data(bytes);
	for (std::size_t i = 0; i < bytes; ++i)
		data[i] = static_cast<std::uint8_t>(seed + i * 29 + (i >> 4));
	return data;
}

TextureRegion Region(std::uint32_t width, std::uint32_t height, std::uint32_t level = 0, std::uint32_t slice = 0)
{
	TextureRegion region;
	region.level = level;
	region.slice = slice;
	region.width = width;
	region.height = height;
	return region;
}

TEST(RenderTextureDevice, CubeFacesKeepTheirOwnBytes)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.kind = TextureKind::Cube;
	desc.format = PixelFormat::BGRA8;
	desc.width = 8;
	desc.height = 8;
	desc.levels = 2;
	const TextureId cube = device->Create_Texture(desc);
	ASSERT_TRUE(cube);
	for (std::uint32_t level = 0; level < 2; ++level)
	{
		const std::uint32_t size = 8 >> level;
		std::vector<std::vector<std::uint8_t>> faces;
		for (std::uint32_t face = 0; face < 6; ++face)
		{
			faces.push_back(Pattern(std::size_t(size) * size * 4, std::uint8_t(face * 40 + level)));
			device->Upload_Texture(cube, Region(size, size, level, face), faces.back().data(), size * 4, 0);
		}
		for (std::uint32_t face = 0; face < 6; ++face)
			EXPECT_EQ(Read(*device, cube, Region(size, size, level, face), size * 4, size), faces[face])
				<< "face " << face << " level " << level;
	}
}

TEST(RenderTextureDevice, VolumeSlicesRoundTrip)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.kind = TextureKind::Volume;
	desc.format = PixelFormat::RGBA8;
	desc.width = 4;
	desc.height = 4;
	desc.depth = 4;
	const TextureId volume = device->Create_Texture(desc);
	ASSERT_TRUE(volume);
	TextureRegion whole = Region(4, 4);
	whole.depth = 4;
	const auto data = Pattern(4 * 4 * 4 * 4, 7);
	device->Upload_Texture(volume, whole, data.data(), 16, 64);
	EXPECT_EQ(Read(*device, volume, whole, 16, 16), data);

	TextureRegion middle = Region(2, 2);
	middle.x = 1;
	middle.y = 2;
	middle.z = 1;
	middle.depth = 2;
	const auto patch = Pattern(2 * 2 * 2 * 4, 90);
	device->Upload_Texture(volume, middle, patch.data(), 8, 16);
	EXPECT_EQ(Read(*device, volume, middle, 8, 4), patch);
}

TEST(RenderTextureDevice, FullMipChainDownToOnePixel)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	for (const PixelFormat format : {PixelFormat::BGRA8, PixelFormat::BC1, PixelFormat::BC3})
	{
		const FormatInfo info = Format_Info(format);
		if (info.blockWidth > 1 && !device->Caps().bcTextures)
			continue;
		TextureDesc desc;
		desc.format = format;
		desc.width = 16;
		desc.height = 8;
		desc.levels = 5;
		const TextureId texture = device->Create_Texture(desc);
		ASSERT_TRUE(texture);
		for (std::uint32_t level = 0; level < 5; ++level)
		{
			const std::uint32_t width = std::max(16u >> level, 1u);
			const std::uint32_t height = std::max(8u >> level, 1u);
			const std::uint32_t rowBytes = (width + info.blockWidth - 1) / info.blockWidth * info.blockBytes;
			const std::uint32_t rows = (height + info.blockHeight - 1) / info.blockHeight;
			const auto data = Pattern(std::size_t(rowBytes) * rows, std::uint8_t(level * 13 + 1));
			device->Upload_Texture(texture, Region(width, height, level), data.data(), rowBytes, 0);
			EXPECT_EQ(Read(*device, texture, Region(width, height, level), rowBytes, rows), data)
				<< "format " << int(format) << " level " << level;
		}
	}
}

TEST(RenderTextureDevice, CopiesARegionBetweenTextures)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = 8;
	desc.height = 8;
	desc.usage = TextureUsage::Sampled | TextureUsage::CopySource | TextureUsage::CopyDestination;
	const TextureId source = device->Create_Texture(desc);
	const TextureId destination = device->Create_Texture(desc);
	ASSERT_TRUE(source);
	ASSERT_TRUE(destination);
	const auto sourceData = Pattern(8 * 8 * 4, 3);
	const auto destinationData = Pattern(8 * 8 * 4, 150);
	device->Upload_Texture(source, Region(8, 8), sourceData.data(), 32, 0);
	device->Upload_Texture(destination, Region(8, 8), destinationData.data(), 32, 0);

	TextureRegion from = Region(3, 2);
	from.x = 1;
	from.y = 4;
	TextureRegion to = Region(3, 2);
	to.x = 5;
	to.y = 0;
	device->Copy_Texture(source, from, destination, to);

	auto expected = destinationData;
	for (std::uint32_t y = 0; y < 2; ++y)
		for (std::uint32_t x = 0; x < 3; ++x)
			for (std::uint32_t c = 0; c < 4; ++c)
				expected[((to.y + y) * 8 + to.x + x) * 4 + c] = sourceData[((from.y + y) * 8 + from.x + x) * 4 + c];
	EXPECT_EQ(Read(*device, destination, Region(8, 8), 32, 8), expected);
}

TEST(RenderTextureDevice, CopiesACubeFaceIntoATexture)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc cubeDesc;
	cubeDesc.kind = TextureKind::Cube;
	cubeDesc.format = PixelFormat::RGBA8;
	cubeDesc.width = 4;
	cubeDesc.height = 4;
	const TextureId cube = device->Create_Texture(cubeDesc);
	TextureDesc flatDesc;
	flatDesc.format = PixelFormat::RGBA8;
	flatDesc.width = 4;
	flatDesc.height = 4;
	const TextureId flat = device->Create_Texture(flatDesc);
	ASSERT_TRUE(cube);
	ASSERT_TRUE(flat);
	const auto face = Pattern(4 * 4 * 4, 61);
	device->Upload_Texture(cube, Region(4, 4, 0, 3), face.data(), 16, 0);
	device->Copy_Texture(cube, Region(4, 4, 0, 3), flat, Region(4, 4));
	EXPECT_EQ(Read(*device, flat, Region(4, 4), 16, 4), face);
}

TEST(RenderTextureDevice, ReleasedTexturesAreForgotten)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.format = PixelFormat::RGBA8;
	desc.width = 4;
	desc.height = 4;
	const TextureId texture = device->Create_Texture(desc);
	ASSERT_TRUE(texture);
	device->Release_Texture(texture);
	EXPECT_FALSE(device->Read_Texture(texture, Region(4, 4)));
	const auto data = Pattern(64, 1);
	device->Upload_Texture(texture, Region(4, 4), data.data(), 16, 0);
	device->Release_Texture(texture);
}

TEST(RenderTextureDevice, CreatesEveryTextureTheMirrorCanPlan)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	int planned = 0;
	for (int format = int(LegacyFormat::Unknown) + 1; format <= int(LegacyFormat::D32); ++format)
		for (const TextureRole role : {TextureRole::Sampled, TextureRole::RenderTarget, TextureRole::DepthTarget})
			for (const TextureKind kind : {TextureKind::Texture2D, TextureKind::Cube, TextureKind::Volume})
			{
				TextureRequest request;
				request.kind = kind;
				request.width = 16;
				request.height = 16;
				request.depth = kind == TextureKind::Volume ? 4 : 1;
				request.legacyFormat = static_cast<LegacyFormat>(format);
				request.role = role;
				request.copySource = role == TextureRole::RenderTarget;
				request.copyDestination = true;
				TexturePlan plan;
				if (!Build_Texture_Plan(request, device->Caps(), plan))
					continue;
				++planned;
				EXPECT_TRUE(device->Create_Texture(plan.desc))
					<< "format " << format << " role " << int(role) << " kind " << int(kind);
			}
	EXPECT_GT(planned, 40);
}

TEST(RenderTextureDevice, OpaqueRenderTargetClearsAndReadsBack)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc desc;
	desc.format = PixelFormat::BGRX8;
	desc.width = 4;
	desc.height = 4;
	desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource | TextureUsage::CopyDestination;
	const TextureId target = device->Create_Texture(desc);
	ASSERT_TRUE(target);
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[2] = 1.0f;
	device->Begin_Pass(pass);
	device->End_Pass();
	device->End_Frame();
	const auto pixels = Read(*device, target, Region(4, 4), 16, 4);
	ASSERT_EQ(pixels.size(), 64u);
	EXPECT_EQ(pixels[0], 255);
	EXPECT_EQ(pixels[2], 0);
}

TEST(RenderTextureDevice, DirtyRectanglesUploadOnlyWhatChanged)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureRequest request;
	request.width = 32;
	request.height = 32;
	request.requestedLevels = 1;
	request.legacyFormat = LegacyFormat::R5G6B5;
	request.role = TextureRole::CpuDynamic;
	request.copyDestination = true;
	TexturePlan plan;
	std::string error;
	ASSERT_TRUE(Build_Texture_Plan(request, device->Caps(), plan, &error)) << error;
	const TextureId texture = device->Create_Texture(plan.desc);
	ASSERT_TRUE(texture);
	const std::uint32_t sourcePitch = 32 * 2;
	std::vector<std::uint8_t> source = Pattern(sourcePitch * 32, 3);
	auto upload = [&](const TextureRegion &region) {
		const SubresourceLayout layout = Compute_Destination_Layout(plan.desc.format, region.width, region.height, 1);
		std::vector<std::uint8_t> staging(layout.totalBytes);
		ConvertSubresourceDesc convert;
		convert.sourceFormat = plan.sourceFormat;
		convert.width = region.width;
		convert.height = region.height;
		convert.depth = 1;
		convert.source = source.data() + region.y * sourcePitch + region.x * 2;
		convert.sourceRowPitch = sourcePitch;
		convert.sourceSlicePitch = sourcePitch * region.height;
		convert.destination = staging.data();
		convert.destinationRowPitch = layout.rowBytes;
		convert.destinationSlicePitch = layout.sliceBytes;
		convert.options.supportsPacked16 = device->Caps().packed16;
		ASSERT_TRUE(Convert_Subresource(convert));
		device->Upload_Texture(texture, region, staging.data(), layout.rowBytes, layout.sliceBytes);
	};
	DirtyRectAccumulator dirty = DirtyRectAccumulator::From_Texture_Desc(plan.desc);
	dirty.Mark_All();
	for (const TextureRegion &region : dirty.Drain_Regions())
		upload(region);
	const std::vector<std::uint8_t> before = source;
	for (std::uint32_t y = 5; y < 9; ++y)
		for (std::uint32_t x = 7; x < 19; ++x)
			source[y * sourcePitch + x * 2] ^= 0xff;
	source[30 * sourcePitch + 30 * 2 + 1] ^= 0x5a;
	ASSERT_TRUE(dirty.Mark_Rect(0, 7, 5, 12, 4));
	ASSERT_TRUE(dirty.Mark_Rect(0, 30, 30, 1, 1));
	const std::vector<TextureRegion> regions = dirty.Drain_Regions();
	ASSERT_FALSE(regions.empty());
	std::uint64_t uploaded = 0;
	for (const TextureRegion &region : regions)
	{
		uploaded += std::uint64_t(region.width) * region.height;
		upload(region);
	}
	EXPECT_LT(uploaded, 32u * 32u / 4);
	EXPECT_TRUE(dirty.Empty());
	const SubresourceLayout whole = Compute_Destination_Layout(plan.desc.format, 32, 32, 1);
	std::vector<std::uint8_t> expected(whole.totalBytes);
	ConvertSubresourceDesc convert;
	convert.sourceFormat = plan.sourceFormat;
	convert.width = 32;
	convert.height = 32;
	convert.depth = 1;
	convert.source = source.data();
	convert.sourceRowPitch = sourcePitch;
	convert.sourceSlicePitch = sourcePitch * 32;
	convert.destination = expected.data();
	convert.destinationRowPitch = whole.rowBytes;
	convert.destinationSlicePitch = whole.sliceBytes;
	convert.options.supportsPacked16 = device->Caps().packed16;
	ASSERT_TRUE(Convert_Subresource(convert));
	EXPECT_NE(source, before);
	EXPECT_EQ(Read(*device, texture, Region(32, 32), whole.rowBytes, 32), expected);
}

TEST(RenderTextureDevice, ReadsDepthBackAsFloats)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	std::vector<PixelFormat> formats = {PixelFormat::Depth16, PixelFormat::Depth32Float, PixelFormat::Depth32FloatStencil8};
	if (device->Caps().depth24Stencil8)
		formats.push_back(PixelFormat::Depth24Stencil8);
	for (const PixelFormat format : formats)
	{
		TextureDesc desc;
		desc.format = format;
		desc.width = 8;
		desc.height = 6;
		desc.usage = TextureUsage::DepthTarget;
		const TextureId depth = device->Create_Texture(desc);
		ASSERT_TRUE(depth);
		const TextureId color = device->Create_Texture([] {
			TextureDesc colorDesc;
			colorDesc.format = PixelFormat::BGRA8;
			colorDesc.width = 8;
			colorDesc.height = 6;
			colorDesc.usage = TextureUsage::ColorTarget;
			return colorDesc;
		}());
		ASSERT_TRUE(color);
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = color;
		pass.color[0].load = LoadAction::Clear;
		pass.depth.texture = depth;
		pass.depth.depthLoad = LoadAction::Clear;
		pass.depth.clearDepth = 0.25f;
		pass.depth.depthStore = StoreAction::Store;
		pass.depth.stencilLoad = LoadAction::Clear;
		pass.depth.stencilStore = StoreAction::DontCare;
		device->Begin_Pass(pass);
		device->End_Pass();
		device->End_Frame();
		TextureRegion region = Region(5, 3);
		region.x = 2;
		region.y = 1;
		const auto bytes = Read(*device, depth, region, 5 * 4, 3);
		ASSERT_EQ(bytes.size(), 60u) << int(format);
		for (std::size_t i = 0; i < 15; ++i)
		{
			float value = 0.0f;
			std::memcpy(&value, bytes.data() + i * 4, 4);
			EXPECT_NEAR(value, 0.25f, 1.0f / 65535.0f) << int(format) << " texel " << i;
		}
		TextureRegion outside = Region(8, 6);
		outside.x = 1;
		EXPECT_FALSE(device->Read_Texture(depth, outside));
	}
}

TEST(RenderTextureDevice, MultisampledClearResolvesIntoASingleSampleTarget)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	TextureDesc msaa;
	msaa.format = PixelFormat::BGRA8;
	msaa.width = 8;
	msaa.height = 4;
	msaa.samples = 4;
	msaa.usage = TextureUsage::ColorTarget;
	const TextureId samples = device->Create_Texture(msaa);
	ASSERT_TRUE(samples);
	TextureDesc single = msaa;
	single.samples = 1;
	single.usage = TextureUsage::ColorTarget | TextureUsage::Sampled | TextureUsage::CopySource;
	const TextureId resolved = device->Create_Texture(single);
	ASSERT_TRUE(resolved);
	TextureDesc depthDesc = msaa;
	depthDesc.format = PixelFormat::Depth32Float;
	depthDesc.usage = TextureUsage::DepthTarget;
	const TextureId depth = device->Create_Texture(depthDesc);
	ASSERT_TRUE(depth);

	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = samples;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].store = StoreAction::DontCare;
	pass.color[0].clearColor[0] = 1.0f;
	pass.color[0].clearColor[1] = 0.5f;
	pass.color[0].clearColor[2] = 0.25f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.color[0].resolveTarget = resolved;
	pass.depth.texture = depth;
	pass.depth.depthLoad = LoadAction::Clear;
	pass.depth.depthStore = StoreAction::DontCare;
	pass.depth.stencilLoad = LoadAction::DontCare;
	pass.depth.stencilStore = StoreAction::DontCare;
	device->Begin_Pass(pass);
	device->End_Pass();
	device->End_Frame();

	const auto pixels = Read(*device, resolved, Region(8, 4), 8 * 4, 4);
	ASSERT_EQ(pixels.size(), 128u);
	for (std::size_t texel = 0; texel < 32; ++texel)
	{
		EXPECT_NEAR(pixels[texel * 4 + 0], 64, 1) << texel;
		EXPECT_NEAR(pixels[texel * 4 + 1], 128, 1) << texel;
		EXPECT_EQ(pixels[texel * 4 + 2], 255) << texel;
		EXPECT_EQ(pixels[texel * 4 + 3], 255) << texel;
	}
	EXPECT_FALSE(device->Read_Texture(samples, Region(8, 4)));
}

TEST(RenderTextureDevice, ResolvesAtEverySampleCountTheCapsOffer)
{
	auto device = Make_Device();
	ASSERT_TRUE(device);
	const std::uint32_t mask = device->Caps().sampleCountMask;
	EXPECT_EQ(mask & 1u, 1u);
	EXPECT_EQ(mask & ~0xfu, 0u);
	const PixelFormat depthFormat =
		device->Caps().depth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;
	for (std::uint32_t bit = 1; bit < 4; ++bit)
	{
		if ((mask & (1u << bit)) == 0)
			continue;
		const std::uint32_t samples = 1u << bit;
		TextureDesc msaa;
		msaa.format = PixelFormat::BGRA8;
		msaa.width = 4;
		msaa.height = 2;
		msaa.samples = samples;
		msaa.usage = TextureUsage::ColorTarget;
		const TextureId color = device->Create_Texture(msaa);
		ASSERT_TRUE(color) << samples;
		TextureDesc depthDesc = msaa;
		depthDesc.format = depthFormat;
		depthDesc.usage = TextureUsage::DepthTarget;
		const TextureId depth = device->Create_Texture(depthDesc);
		ASSERT_TRUE(depth) << samples;
		TextureDesc single = msaa;
		single.samples = 1;
		single.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
		const TextureId resolved = device->Create_Texture(single);
		ASSERT_TRUE(resolved) << samples;

		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = color;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].store = StoreAction::DontCare;
		pass.color[0].clearColor[0] = 0.0f;
		pass.color[0].clearColor[1] = 1.0f;
		pass.color[0].clearColor[2] = 1.0f;
		pass.color[0].clearColor[3] = 1.0f;
		pass.color[0].resolveTarget = resolved;
		pass.depth.texture = depth;
		pass.depth.depthLoad = LoadAction::Clear;
		pass.depth.depthStore = StoreAction::DontCare;
		pass.depth.stencilLoad = LoadAction::Clear;
		pass.depth.stencilStore = StoreAction::DontCare;
		device->Begin_Pass(pass);
		device->End_Pass();
		device->End_Frame();

		const auto pixels = Read(*device, resolved, Region(4, 2), 4 * 4, 2);
		ASSERT_EQ(pixels.size(), 32u) << samples;
		for (std::size_t texel = 0; texel < 8; ++texel)
		{
			EXPECT_EQ(pixels[texel * 4 + 0], 255) << samples << " " << texel;
			EXPECT_EQ(pixels[texel * 4 + 1], 255) << samples << " " << texel;
			EXPECT_EQ(pixels[texel * 4 + 2], 0) << samples << " " << texel;
		}
		EXPECT_FALSE(device->Read_Texture(color, Region(4, 2)));
		device->Release_Texture(color);
		device->Release_Texture(depth);
		device->Release_Texture(resolved);
	}
}
}
