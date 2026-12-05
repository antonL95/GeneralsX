#include "RenderSkinStreams.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

std::unique_ptr<Device> Make_Skin_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

std::vector<std::uint8_t> Read_Back(Device &device, BufferId buffer, std::uint32_t offset, std::uint32_t bytes)
{
	const ReadbackId readback = device.Read_Buffer(buffer, offset, bytes);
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
	std::vector<std::uint8_t> data(bytes);
	EXPECT_TRUE(device.Take_Readback(readback, data.data(), bytes));
	return data;
}

std::vector<std::uint8_t> Vertices(SkinLayout layout, std::uint32_t count, std::uint8_t poseSeed, std::uint8_t staticSeed)
{
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	std::vector<std::uint8_t> data(count * info.stride);
	for (std::uint32_t vertex = 0; vertex < count; ++vertex)
		for (std::uint32_t byte = 0; byte < info.stride; ++byte)
		{
			const std::uint8_t seed = byte < info.poseBytes ? poseSeed : staticSeed;
			data[vertex * info.stride + byte] = static_cast<std::uint8_t>(seed + vertex * 31 + byte * 7);
		}
	return data;
}

std::vector<std::uint8_t> Pose_Part(SkinLayout layout, const std::vector<std::uint8_t> &vertices, std::uint32_t count)
{
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	std::vector<std::uint8_t> pose(count * info.poseBytes);
	std::vector<std::uint8_t> fixed(count * info.staticBytes());
	Split_Skin(layout, vertices.data(), count, pose.data(), fixed.data());
	return pose;
}

std::vector<std::uint8_t> Static_Part(SkinLayout layout, const std::vector<std::uint8_t> &vertices, std::uint32_t count)
{
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	std::vector<std::uint8_t> pose(count * info.poseBytes);
	std::vector<std::uint8_t> fixed(count * info.staticBytes());
	Split_Skin(layout, vertices.data(), count, pose.data(), fixed.data());
	return fixed;
}
}

TEST(RenderSkinStreams, LayoutsMatchTheVertexStructs)
{
	EXPECT_EQ(Skin_Layout_Info(SkinLayout::Dx8).stride, 44u);
	EXPECT_EQ(Skin_Layout_Info(SkinLayout::Dx8).poseBytes, 24u);
	EXPECT_EQ(Skin_Layout_Info(SkinLayout::Effect).stride, 68u);
	EXPECT_EQ(Skin_Layout_Info(SkinLayout::Effect).poseBytes, 48u);
}

TEST(RenderSkinStreams, SplitThenJoinRestoresEveryByteInBothLayouts)
{
	for (const SkinLayout layout : {SkinLayout::Dx8, SkinLayout::Effect})
	{
		const SkinLayoutInfo info = Skin_Layout_Info(layout);
		const std::uint32_t count = 37;
		const auto vertices = Vertices(layout, count, 11, 200);
		std::vector<std::uint8_t> pose(count * info.poseBytes);
		std::vector<std::uint8_t> fixed(count * info.staticBytes());
		Split_Skin(layout, vertices.data(), count, pose.data(), fixed.data());
		for (std::uint32_t vertex = 0; vertex < count; ++vertex)
		{
			EXPECT_EQ(std::memcmp(pose.data() + vertex * info.poseBytes, vertices.data() + vertex * info.stride, info.poseBytes), 0);
			EXPECT_EQ(std::memcmp(fixed.data() + vertex * info.staticBytes(),
						  vertices.data() + vertex * info.stride + info.poseBytes, info.staticBytes()),
				0);
		}
		std::vector<std::uint8_t> joined(vertices.size(), 0);
		Join_Skin(layout, pose.data(), fixed.data(), count, joined.data());
		EXPECT_EQ(joined, vertices);
	}
}

TEST(RenderSkinStreams, FirstWriteCreatesBuffersHoldingTheSplitParts)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	for (const SkinLayout layout : {SkinLayout::Dx8, SkinLayout::Effect})
	{
		const SkinLayoutInfo info = Skin_Layout_Info(layout);
		const std::uint32_t count = 24;
		const auto vertices = Vertices(layout, count, 3, 90);
		const SkinWrite write = streams.Write(1, 100, layout, vertices.data(), count);
		ASSERT_EQ(write.result, SkinWriteResult::Written);
		ASSERT_TRUE(write.pose);
		ASSERT_TRUE(write.fixed);
		EXPECT_EQ(write.pose.value, streams.Pose_Buffer(1, layout).value);
		EXPECT_EQ(write.fixed.value, streams.Static_Buffer(100, layout).value);
		const auto pose = Read_Back(*device, write.pose, 0, count * info.poseBytes);
		const auto fixed = Read_Back(*device, write.fixed, 0, count * info.staticBytes());
		EXPECT_EQ(pose, Pose_Part(layout, vertices, count));
		EXPECT_EQ(fixed, Static_Part(layout, vertices, count));
		std::vector<std::uint8_t> joined(vertices.size());
		Join_Skin(layout, pose.data(), fixed.data(), count, joined.data());
		EXPECT_EQ(joined, vertices);
	}
	EXPECT_EQ(streams.Stats().poseBuffers, 2u);
	EXPECT_EQ(streams.Stats().staticBuffers, 2u);
	EXPECT_EQ(streams.Stats().heldBytes, 24u * 44u + 24u * 68u);
}

TEST(RenderSkinStreams, InstancesOfOneModelShareTheStaticBuffer)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 10;
	const auto a = Vertices(SkinLayout::Dx8, count, 1, 50);
	const auto b = Vertices(SkinLayout::Dx8, count, 2, 50);
	const SkinWrite first = streams.Write(1, 7, SkinLayout::Dx8, a.data(), count);
	const SkinWrite second = streams.Write(2, 7, SkinLayout::Dx8, b.data(), count);
	EXPECT_EQ(first.fixed.value, second.fixed.value);
	EXPECT_NE(first.pose.value, second.pose.value);
	EXPECT_EQ(streams.Stats().staticCreated, 1u);
	EXPECT_EQ(streams.Stats().staticChanged, 0u);
}

TEST(RenderSkinStreams, SamePoseAgainSkipsTheUpload)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 8;
	const auto vertices = Vertices(SkinLayout::Effect, count, 5, 60);
	streams.Write(1, 2, SkinLayout::Effect, vertices.data(), count);
	streams.Mark_Drawn(1, SkinLayout::Effect);
	EXPECT_EQ(streams.Write(1, 2, SkinLayout::Effect, vertices.data(), count).result, SkinWriteResult::RewriteSame);
	streams.Next_Frame();
	EXPECT_EQ(streams.Write(1, 2, SkinLayout::Effect, vertices.data(), count).result, SkinWriteResult::RewriteSame);
	EXPECT_EQ(streams.Stats().rewriteSame, 2u);
	EXPECT_EQ(streams.Stats().uploadedBytes, 0u);
	EXPECT_EQ(streams.Stats().fallback, 0u);
}

TEST(RenderSkinStreams, NewPoseInALaterFrameUpdatesThePoseBuffer)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 12;
	const auto pose1 = Vertices(SkinLayout::Dx8, count, 10, 70);
	const auto pose2 = Vertices(SkinLayout::Dx8, count, 20, 70);
	streams.Write(1, 2, SkinLayout::Dx8, pose1.data(), count);
	streams.Mark_Drawn(1, SkinLayout::Dx8);
	streams.Next_Frame();
	const SkinWrite write = streams.Write(1, 2, SkinLayout::Dx8, pose2.data(), count);
	EXPECT_EQ(write.result, SkinWriteResult::Written);
	EXPECT_EQ(Read_Back(*device, write.pose, 0, count * 24), Pose_Part(SkinLayout::Dx8, pose2, count));
	EXPECT_EQ(streams.Stats().uploadedBytes, count * 24u);
	EXPECT_EQ(streams.Stats().fallback, 0u);
}

TEST(RenderSkinStreams, NewPoseBeforeTheFirstDrawOfTheFrameReplacesThePose)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 12;
	const auto pose1 = Vertices(SkinLayout::Dx8, count, 10, 70);
	const auto pose2 = Vertices(SkinLayout::Dx8, count, 20, 70);
	streams.Write(1, 2, SkinLayout::Dx8, pose1.data(), count);
	const SkinWrite write = streams.Write(1, 2, SkinLayout::Dx8, pose2.data(), count);
	EXPECT_EQ(write.result, SkinWriteResult::RewrittenBeforeDraw);
	EXPECT_EQ(Read_Back(*device, write.pose, 0, count * 24), Pose_Part(SkinLayout::Dx8, pose2, count));
	EXPECT_EQ(streams.Stats().rewrittenBeforeDraw, 1u);
	EXPECT_EQ(streams.Stats().fallback, 0u);
}

TEST(RenderSkinStreams, NewPoseAfterADrawInTheSameFrameFallsBackToTransientMemory)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	for (const SkinLayout layout : {SkinLayout::Dx8, SkinLayout::Effect})
	{
		const SkinLayoutInfo info = Skin_Layout_Info(layout);
		const std::uint32_t count = 16;
		const std::uint32_t poseBytes = count * info.poseBytes;
		const std::uint64_t instance = layout == SkinLayout::Dx8 ? 1 : 2;
		const auto pose1 = Vertices(layout, count, 30, 80);
		const auto pose2 = Vertices(layout, count, 40, 80);
		streams.Next_Frame();
		device->Begin_Frame();
		const SkinWrite first = streams.Write(instance, 9, layout, pose1.data(), count);
		ASSERT_EQ(first.result, SkinWriteResult::Written);
		streams.Mark_Drawn(instance, layout);
		const SkinWrite second = streams.Write(instance, 9, layout, pose2.data(), count);
		ASSERT_EQ(second.result, SkinWriteResult::Fallback);
		ASSERT_TRUE(second.transient);
		EXPECT_EQ(second.pose.value, first.pose.value);
		const ReadbackId poseReadback = device->Read_Buffer(first.pose, 0, poseBytes);
		const ReadbackId transientReadback = device->Read_Buffer(second.transient.buffer, second.transient.offset, poseBytes);
		device->End_Frame();
		ASSERT_TRUE(poseReadback);
		ASSERT_TRUE(transientReadback);
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!device->Readback_Ready(poseReadback) || !device->Readback_Ready(transientReadback))
		{
			ASSERT_LT(std::chrono::steady_clock::now(), end);
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		std::vector<std::uint8_t> held(poseBytes);
		std::vector<std::uint8_t> transient(poseBytes);
		ASSERT_TRUE(device->Take_Readback(poseReadback, held.data(), poseBytes));
		ASSERT_TRUE(device->Take_Readback(transientReadback, transient.data(), poseBytes));
		EXPECT_EQ(held, Pose_Part(layout, pose1, count));
		EXPECT_EQ(transient, Pose_Part(layout, pose2, count));
	}
	EXPECT_EQ(streams.Stats().fallback, 2u);
	EXPECT_EQ(streams.Stats().fallbackBytes, 16u * 24u + 16u * 48u);
	EXPECT_EQ(streams.Stats().uploadedBytes, 0u);
}

TEST(RenderSkinStreams, ChangedStaticBytesAreCountedAndTheStoredCopyIsKept)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 6;
	const auto first = Vertices(SkinLayout::Effect, count, 1, 100);
	const auto colourAnimated = Vertices(SkinLayout::Effect, count, 1, 101);
	const SkinWrite a = streams.Write(1, 4, SkinLayout::Effect, first.data(), count);
	const SkinWrite b = streams.Write(2, 4, SkinLayout::Effect, colourAnimated.data(), count);
	EXPECT_EQ(a.fixed.value, b.fixed.value);
	EXPECT_EQ(streams.Stats().staticChanged, 1u);
	EXPECT_EQ(Read_Back(*device, b.fixed, 0, count * 20), Static_Part(SkinLayout::Effect, first, count));
}

TEST(RenderSkinStreams, ReleasingInstancesAndModelsReturnsTheHeldBytes)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const std::uint32_t count = 9;
	const auto dx8 = Vertices(SkinLayout::Dx8, count, 1, 2);
	const auto effect = Vertices(SkinLayout::Effect, count, 1, 2);
	streams.Write(1, 5, SkinLayout::Dx8, dx8.data(), count);
	streams.Write(1, 5, SkinLayout::Effect, effect.data(), count);
	streams.Write(2, 5, SkinLayout::Dx8, dx8.data(), count);
	EXPECT_EQ(streams.Stats().heldBytes, 2u * count * 24 + count * 48 + count * 20 + count * 20);
	streams.Release_Instance(1);
	EXPECT_FALSE(streams.Pose_Buffer(1, SkinLayout::Dx8));
	EXPECT_FALSE(streams.Pose_Buffer(1, SkinLayout::Effect));
	EXPECT_TRUE(streams.Pose_Buffer(2, SkinLayout::Dx8));
	EXPECT_EQ(streams.Stats().poseBuffers, 1u);
	streams.Release_Model(5);
	EXPECT_FALSE(streams.Static_Buffer(5, SkinLayout::Dx8));
	EXPECT_EQ(streams.Stats().staticBuffers, 0u);
	streams.Release_Instance(2);
	EXPECT_EQ(streams.Stats().heldBytes, 0u);
}

TEST(RenderSkinStreams, AVertexCountChangeReplacesTheBuffers)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	const auto small = Vertices(SkinLayout::Dx8, 4, 1, 2);
	const auto large = Vertices(SkinLayout::Dx8, 8, 1, 2);
	streams.Write(1, 3, SkinLayout::Dx8, small.data(), 4);
	const SkinWrite write = streams.Write(1, 3, SkinLayout::Dx8, large.data(), 8);
	EXPECT_EQ(write.result, SkinWriteResult::Written);
	EXPECT_EQ(Read_Back(*device, write.pose, 0, 8 * 24), Pose_Part(SkinLayout::Dx8, large, 8));
	EXPECT_EQ(Read_Back(*device, write.fixed, 0, 8 * 20), Static_Part(SkinLayout::Dx8, large, 8));
	EXPECT_EQ(streams.Stats().heldBytes, 8u * 44u);
	EXPECT_EQ(streams.Stats().poseBuffers, 1u);
	EXPECT_EQ(streams.Stats().staticBuffers, 1u);
}

TEST(RenderSkinStreams, EmptyWritesFailWithoutCreatingBuffers)
{
	auto device = Make_Skin_Device();
	ASSERT_TRUE(device);
	SkinStreams streams(*device);
	EXPECT_EQ(streams.Write(1, 2, SkinLayout::Dx8, nullptr, 4).result, SkinWriteResult::Failed);
	const auto vertices = Vertices(SkinLayout::Dx8, 1, 1, 2);
	EXPECT_EQ(streams.Write(1, 2, SkinLayout::Dx8, vertices.data(), 0).result, SkinWriteResult::Failed);
	EXPECT_EQ(streams.Stats().failed, 2u);
	EXPECT_EQ(streams.Stats().poseBuffers, 0u);
	EXPECT_EQ(streams.Stats().staticBuffers, 0u);
}
