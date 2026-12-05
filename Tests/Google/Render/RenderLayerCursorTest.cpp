#include "LayerCursorPass.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;
using namespace RetailFX;

constexpr std::uint32_t size = 8;
constexpr std::uint32_t imageWidth = 2;
constexpr std::uint32_t imageHeight = 2;
constexpr std::int32_t cursorX = 5;
constexpr std::int32_t cursorY = 4;
constexpr std::int32_t hotspotX = 2;
constexpr std::int32_t hotspotY = 1;
constexpr std::uint32_t left = cursorX - hotspotX;
constexpr std::uint32_t top = cursorY - hotspotY;
using Pixel = std::array<std::uint8_t, 4>;
using Overlay = std::array<Pixel, size * size>;
constexpr Pixel black{0, 0, 0, 255};
constexpr std::array<Pixel, 4> chart{{{21, 61, 181, 255}, {81, 151, 11, 255},
	{161, 41, 101, 255}, {231, 11, 71, 255}}};

std::shared_ptr<const LayerCursorImage> Make_Image(Pixel first = chart[0])
{
	std::vector<std::uint8_t> bgra;
	bgra.insert(bgra.end(), first.begin(), first.end());
	for (std::size_t i = 1; i < chart.size(); ++i)
		bgra.insert(bgra.end(), chart[i].begin(), chart[i].end());
	return std::make_shared<const LayerCursorImage>(imageWidth, imageHeight, std::move(bgra));
}

LayerCursorState Visible(std::shared_ptr<const LayerCursorImage> image)
{
	return {cursorX, cursorY, hotspotX, hotspotY, true, std::move(image)};
}

TEST(RenderLayerCursorMailbox, TakesOnlyTheLatestPublication)
{
	LayerCursorMailbox mailbox;
	const auto image = Make_Image();
	std::thread cursorThread([&] {
		mailbox.Publish(Visible(image));
		mailbox.Publish({.x = 7, .y = 6, .visible = false});
	});
	cursorThread.join();
	const auto latest = mailbox.Take_Latest();
	ASSERT_TRUE(latest);
	EXPECT_FALSE(latest->visible);
	EXPECT_EQ(latest->x, 7);
	EXPECT_EQ(latest->y, 6);
	EXPECT_FALSE(mailbox.Take_Latest());
}

class RenderLayerCursor : public testing::Test
{
protected:
	void SetUp() override
	{
		device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
		ASSERT_TRUE(device) << error;
		cursor = std::make_unique<LayerCursorPass>(*device, PixelFormat::BGRA8);
		TextureDesc desc;
		desc.width = desc.height = size;
		desc.format = PixelFormat::BGRA8;
		desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
		target = device->Create_Texture(desc);
		ASSERT_TRUE(target);
	}

	void Begin_Overlay()
	{
		device->Begin_Frame();
		PassDesc pass;
		pass.colorCount = 1;
		pass.color[0].texture = target;
		pass.color[0].load = LoadAction::Clear;
		pass.color[0].clearColor[3] = 1.0f;
		device->Begin_Pass(pass);
	}

	void End_Overlay()
	{
		device->End_Pass();
		device->End_Frame();
	}

	void Read_Overlay(Overlay &result)
	{
		const auto read = device->Read_Texture(target, {.width = size, .height = size});
		ASSERT_TRUE(read);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(read))
		{
			ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Cursor readback timed out";
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		ASSERT_TRUE(device->Take_Readback(read, result.data(), size * sizeof(Pixel)));
	}

	std::unique_ptr<Device> device;
	std::unique_ptr<LayerCursorPass> cursor;
	LayerCursorMailbox mailbox;
	TextureId target;
	std::string error;
};

TEST_F(RenderLayerCursor, DrawsATexelExactChartAtTheDrawableHotspot)
{
	mailbox.Publish(Visible(Make_Image()));
	ASSERT_TRUE(cursor->Prepare_Before_Overlay(mailbox, error)) << error;
	Begin_Overlay();
	const bool drawn = cursor->Draw_In_Overlay(size, size, error);
	End_Overlay();
	ASSERT_TRUE(drawn) << error;
	Overlay actual{};
	Read_Overlay(actual);
	for (std::uint32_t y = 0; y < size; ++y)
		for (std::uint32_t x = 0; x < size; ++x)
		{
			const bool inside = left <= x && x < left + imageWidth && top <= y && y < top + imageHeight;
			const auto &expected = inside ? chart[(y - top) * imageWidth + (x - left)] : black;
			EXPECT_EQ(actual[y * size + x], expected) << x << "," << y;
		}
}

TEST_F(RenderLayerCursor, RefusesPrepareAndDrawFromTheCursorThread)
{
	mailbox.Publish(Visible(Make_Image()));
	bool prepared = false;
	bool drawn = false;
	std::string prepareError, drawError;
	std::thread cursorThread([&] {
		prepared = cursor->Prepare_Before_Overlay(mailbox, prepareError);
		drawn = cursor->Draw_In_Overlay(size, size, drawError);
	});
	cursorThread.join();
	EXPECT_FALSE(prepared);
	EXPECT_FALSE(drawn);
	EXPECT_EQ(prepareError, "Layer cursor preparation requires the render thread");
	EXPECT_EQ(drawError, "Layer cursor drawing requires the render thread");
	EXPECT_TRUE(mailbox.Take_Latest());
}

TEST_F(RenderLayerCursor, WorkerPublishesDuringOverlayWithoutRetiringTheSnapshot)
{
	auto first = Make_Image();
	const std::weak_ptr<const LayerCursorImage> lifetime = first;
	mailbox.Publish(Visible(std::move(first)));
	ASSERT_TRUE(cursor->Prepare_Before_Overlay(mailbox, error)) << error;

	Begin_Overlay();
	const Pixel replacement{201, 111, 51, 255};
	std::promise<void> published;
	auto done = published.get_future();
	std::thread cursorThread([&] {
		mailbox.Publish(Visible(Make_Image(replacement)));
		published.set_value();
	});
	const bool publishedBeforeSubmission = done.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
	const bool previousFrameStillAlive = !lifetime.expired();
	const bool drawn = cursor->Draw_In_Overlay(size, size, error);
	End_Overlay();
	cursorThread.join();
	ASSERT_TRUE(publishedBeforeSubmission);
	EXPECT_TRUE(previousFrameStillAlive);
	ASSERT_TRUE(drawn) << error;
	Overlay actual{};
	Read_Overlay(actual);
	EXPECT_EQ(actual[top * size + left], chart[0]);

	ASSERT_TRUE(cursor->Prepare_Before_Overlay(mailbox, error)) << error;
	EXPECT_TRUE(lifetime.expired());
	Begin_Overlay();
	const bool replaced = cursor->Draw_In_Overlay(size, size, error);
	End_Overlay();
	ASSERT_TRUE(replaced) << error;
	Read_Overlay(actual);
	EXPECT_EQ(actual[top * size + left], replacement);

	mailbox.Publish({});
	ASSERT_TRUE(cursor->Prepare_Before_Overlay(mailbox, error)) << error;
	Begin_Overlay();
	const bool hidden = cursor->Draw_In_Overlay(size, size, error);
	End_Overlay();
	ASSERT_TRUE(hidden) << error;
	EXPECT_EQ(device->Last_Frame_Stats().draws, 0u);
}
}
