#include "RenderHeldArrays.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#if !defined(RENDER_TEST_BACKEND)
#define RENDER_TEST_BACKEND Metal
#endif

namespace
{
using namespace Render;

std::unique_ptr<Device> Make_Held_Device()
{
	std::string error;
	auto device = Create_Offscreen_Device(Backend::RENDER_TEST_BACKEND, &error);
	EXPECT_TRUE(device) << error;
	return device;
}

bool Wait_For(Device &device, ReadbackId readback)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback))
	{
		if (std::chrono::steady_clock::now() > end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return true;
}

std::vector<std::uint8_t> Read_Held(Device &device, BufferId buffer, std::uint32_t offset, std::uint32_t bytes)
{
	const ReadbackId readback = device.Read_Buffer(buffer, offset, bytes);
	EXPECT_TRUE(readback);
	if (!readback || !Wait_For(device, readback))
		return {};
	std::vector<std::uint8_t> data(bytes);
	EXPECT_TRUE(device.Take_Readback(readback, data.data(), bytes));
	return data;
}

std::vector<std::uint8_t> Pattern(std::uint32_t bytes, std::uint8_t seed)
{
	std::vector<std::uint8_t> data(bytes);
	for (std::uint32_t i = 0; i < bytes; ++i)
		data[i] = static_cast<std::uint8_t>(seed + i * 13);
	return data;
}

std::uint32_t Size(const std::vector<std::uint8_t> &data)
{
	return static_cast<std::uint32_t>(data.size());
}
}

TEST(RenderHeldArrays, FirstWriteCreatesBuffersHoldingBothArrays)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto vertices = Pattern(680, 1);
	const auto indices = Pattern(240, 2);
	const HeldWrite write = held.Write(7, 1, vertices.data(), Size(vertices), indices.data(), Size(indices));
	ASSERT_EQ(write.result, HeldWriteResult::Created);
	ASSERT_TRUE(write.vertices);
	ASSERT_TRUE(write.indices);
	EXPECT_EQ(write.vertices.value, held.Vertex_Buffer(7).value);
	EXPECT_EQ(write.indices.value, held.Index_Buffer(7).value);
	EXPECT_EQ(Read_Held(*device, write.vertices, 0, Size(vertices)), vertices);
	EXPECT_EQ(Read_Held(*device, write.indices, 0, Size(indices)), indices);
	EXPECT_EQ(held.Stats().arrays, 1u);
	EXPECT_EQ(held.Stats().heldBytes, 920u);
	EXPECT_EQ(held.Generation(7), 1u);
}

TEST(RenderHeldArrays, SameGenerationUploadsNothing)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto vertices = Pattern(136, 3);
	const auto indices = Pattern(24, 4);
	held.Write(1, 5, vertices.data(), Size(vertices), indices.data(), Size(indices));
	held.Mark_Drawn(1);
	const auto other = Pattern(136, 9);
	EXPECT_EQ(held.Write(1, 5, other.data(), Size(other), indices.data(), Size(indices)).result, HeldWriteResult::Same);
	held.Next_Frame();
	EXPECT_EQ(held.Write(1, 5, vertices.data(), Size(vertices), indices.data(), Size(indices)).result, HeldWriteResult::Same);
	EXPECT_EQ(held.Stats().same, 2u);
	EXPECT_EQ(held.Stats().uploadedBytes, 0u);
	EXPECT_EQ(Read_Held(*device, held.Vertex_Buffer(1), 0, Size(vertices)), vertices);
}

TEST(RenderHeldArrays, NewGenerationInALaterFrameReplacesTheArraysInPlace)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto first = Pattern(272, 10);
	const auto second = Pattern(272, 20);
	const auto indices1 = Pattern(48, 30);
	const auto indices2 = Pattern(48, 40);
	const HeldWrite created = held.Write(2, 1, first.data(), Size(first), indices1.data(), Size(indices1));
	held.Mark_Drawn(2);
	held.Next_Frame();
	const HeldWrite replaced = held.Write(2, 2, second.data(), Size(second), indices2.data(), Size(indices2));
	ASSERT_EQ(replaced.result, HeldWriteResult::Replaced);
	EXPECT_EQ(replaced.vertices.value, created.vertices.value);
	EXPECT_EQ(replaced.indices.value, created.indices.value);
	EXPECT_EQ(Read_Held(*device, replaced.vertices, 0, Size(second)), second);
	EXPECT_EQ(Read_Held(*device, replaced.indices, 0, Size(indices2)), indices2);
	EXPECT_EQ(held.Stats().uploadedBytes, 320u);
	EXPECT_EQ(held.Generation(2), 2u);
}

TEST(RenderHeldArrays, NewGenerationBeforeTheFirstDrawOfTheFrameReplaces)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto first = Pattern(68, 1);
	const auto second = Pattern(68, 2);
	held.Write(3, 1, first.data(), Size(first), nullptr, 0);
	const HeldWrite replaced = held.Write(3, 2, second.data(), Size(second), nullptr, 0);
	EXPECT_EQ(replaced.result, HeldWriteResult::Replaced);
	EXPECT_FALSE(replaced.indices);
	EXPECT_EQ(Read_Held(*device, replaced.vertices, 0, Size(second)), second);
	EXPECT_EQ(held.Stats().fallback, 0u);
}

TEST(RenderHeldArrays, ASizeChangeReplacesTheBuffers)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto small = Pattern(68, 1);
	const auto large = Pattern(204, 2);
	const auto indices = Pattern(36, 3);
	held.Write(4, 1, small.data(), Size(small), nullptr, 0);
	held.Next_Frame();
	const HeldWrite replaced = held.Write(4, 2, large.data(), Size(large), indices.data(), Size(indices));
	ASSERT_EQ(replaced.result, HeldWriteResult::Replaced);
	EXPECT_EQ(Read_Held(*device, replaced.vertices, 0, Size(large)), large);
	EXPECT_EQ(Read_Held(*device, replaced.indices, 0, Size(indices)), indices);
	EXPECT_EQ(held.Stats().heldBytes, 240u);
	EXPECT_EQ(held.Stats().arrays, 1u);
}

TEST(RenderHeldArrays, NewGenerationAfterADrawInTheSameFrameFallsBackToTransientMemory)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto first = Pattern(340, 50);
	const auto second = Pattern(340, 60);
	const auto indices1 = Pattern(60, 70);
	const auto indices2 = Pattern(60, 80);
	held.Next_Frame();
	device->Begin_Frame();
	const HeldWrite created = held.Write(5, 1, first.data(), Size(first), indices1.data(), Size(indices1));
	ASSERT_EQ(created.result, HeldWriteResult::Created);
	held.Mark_Drawn(5);
	const HeldWrite fallback = held.Write(5, 2, second.data(), Size(second), indices2.data(), Size(indices2));
	ASSERT_EQ(fallback.result, HeldWriteResult::Fallback);
	ASSERT_TRUE(fallback.transientVertices);
	ASSERT_TRUE(fallback.transientIndices);
	EXPECT_EQ(fallback.vertices.value, created.vertices.value);
	const ReadbackId heldVertices = device->Read_Buffer(created.vertices, 0, Size(first));
	const ReadbackId heldIndices = device->Read_Buffer(created.indices, 0, Size(indices1));
	const ReadbackId copiedVertices =
		device->Read_Buffer(fallback.transientVertices.buffer, fallback.transientVertices.offset, Size(second));
	const ReadbackId copiedIndices =
		device->Read_Buffer(fallback.transientIndices.buffer, fallback.transientIndices.offset, Size(indices2));
	device->End_Frame();
	for (const ReadbackId readback : {heldVertices, heldIndices, copiedVertices, copiedIndices})
	{
		ASSERT_TRUE(readback);
		ASSERT_TRUE(Wait_For(*device, readback));
	}
	std::vector<std::uint8_t> data(Size(first));
	ASSERT_TRUE(device->Take_Readback(heldVertices, data.data(), Size(first)));
	EXPECT_EQ(data, first);
	ASSERT_TRUE(device->Take_Readback(copiedVertices, data.data(), Size(second)));
	EXPECT_EQ(data, second);
	std::vector<std::uint8_t> index(Size(indices1));
	ASSERT_TRUE(device->Take_Readback(heldIndices, index.data(), Size(indices1)));
	EXPECT_EQ(index, indices1);
	ASSERT_TRUE(device->Take_Readback(copiedIndices, index.data(), Size(indices2)));
	EXPECT_EQ(index, indices2);
	EXPECT_EQ(held.Generation(5), 1u);
	EXPECT_EQ(held.Stats().fallback, 1u);
	EXPECT_EQ(held.Stats().fallbackBytes, 400u);
	EXPECT_EQ(held.Stats().uploadedBytes, 0u);

	held.Next_Frame();
	const HeldWrite caughtUp = held.Write(5, 2, second.data(), Size(second), indices2.data(), Size(indices2));
	EXPECT_EQ(caughtUp.result, HeldWriteResult::Replaced);
	EXPECT_EQ(Read_Held(*device, caughtUp.vertices, 0, Size(second)), second);
}

TEST(RenderHeldArrays, KeysAreIndependentAndReleaseReturnsTheHeldBytes)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto a = Pattern(68, 1);
	const auto b = Pattern(136, 2);
	const auto indices = Pattern(12, 3);
	held.Write(10, 1, a.data(), Size(a), indices.data(), Size(indices));
	held.Write(11, 1, b.data(), Size(b), nullptr, 0);
	EXPECT_NE(held.Vertex_Buffer(10).value, held.Vertex_Buffer(11).value);
	EXPECT_EQ(held.Stats().heldBytes, 216u);
	held.Release(10);
	EXPECT_FALSE(held.Vertex_Buffer(10));
	EXPECT_FALSE(held.Index_Buffer(10));
	EXPECT_EQ(Read_Held(*device, held.Vertex_Buffer(11), 0, Size(b)), b);
	EXPECT_EQ(held.Stats().arrays, 1u);
	EXPECT_EQ(held.Stats().heldBytes, 136u);
	held.Release(10);
	held.Release(11);
	EXPECT_EQ(held.Stats().arrays, 0u);
	EXPECT_EQ(held.Stats().heldBytes, 0u);
	EXPECT_EQ(held.Write(10, 1, a.data(), Size(a), nullptr, 0).result, HeldWriteResult::Created);
}

TEST(RenderHeldArrays, InvalidWritesFailWithoutCreatingBuffers)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto vertices = Pattern(68, 1);
	EXPECT_EQ(held.Write(1, 1, nullptr, 68, nullptr, 0).result, HeldWriteResult::Failed);
	EXPECT_EQ(held.Write(1, 1, vertices.data(), 0, nullptr, 0).result, HeldWriteResult::Failed);
	EXPECT_EQ(held.Write(1, 1, vertices.data(), 68, nullptr, 12).result, HeldWriteResult::Failed);
	EXPECT_EQ(held.Write(1, 1, nullptr, 0, nullptr, 12).result, HeldWriteResult::Failed);
	EXPECT_EQ(held.Stats().failed, 4u);
	EXPECT_EQ(held.Stats().arrays, 0u);
	EXPECT_FALSE(held.Vertex_Buffer(1));
}

TEST(RenderHeldArrays, IndexOnlyArraysAreHeldReplacedAndCopiedWithoutAVertexBuffer)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto first = Pattern(96, 1);
	const auto second = Pattern(96, 2);
	const auto longer = Pattern(144, 3);
	const HeldWrite created = held.Write(20, 1, nullptr, 0, first.data(), Size(first));
	ASSERT_EQ(created.result, HeldWriteResult::Created);
	EXPECT_FALSE(created.vertices);
	ASSERT_TRUE(created.indices);
	EXPECT_EQ(Read_Held(*device, created.indices, 0, Size(first)), first);
	EXPECT_EQ(held.Stats().heldBytes, 96u);

	held.Next_Frame();
	device->Begin_Frame();
	held.Mark_Drawn(20);
	const HeldWrite fallback = held.Write(20, 2, nullptr, 0, second.data(), Size(second));
	ASSERT_EQ(fallback.result, HeldWriteResult::Fallback);
	EXPECT_FALSE(fallback.transientVertices);
	ASSERT_TRUE(fallback.transientIndices);
	const ReadbackId copied = device->Read_Buffer(fallback.transientIndices.buffer, fallback.transientIndices.offset, Size(second));
	device->End_Frame();
	ASSERT_TRUE(copied);
	ASSERT_TRUE(Wait_For(*device, copied));
	std::vector<std::uint8_t> data(Size(second));
	ASSERT_TRUE(device->Take_Readback(copied, data.data(), Size(second)));
	EXPECT_EQ(data, second);
	EXPECT_EQ(Read_Held(*device, created.indices, 0, Size(first)), first);

	held.Next_Frame();
	const HeldWrite replaced = held.Write(20, 3, nullptr, 0, longer.data(), Size(longer));
	ASSERT_EQ(replaced.result, HeldWriteResult::Replaced);
	EXPECT_FALSE(replaced.vertices);
	EXPECT_EQ(Read_Held(*device, replaced.indices, 0, Size(longer)), longer);
	EXPECT_EQ(held.Stats().heldBytes, 144u);
	held.Release(20);
	EXPECT_EQ(held.Stats().heldBytes, 0u);
}

TEST(RenderHeldArrays, TrimFreesOnlyArraysUnusedForTheWindow)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto drawn = Pattern(68, 1);
	const auto edge = Pattern(136, 2);
	const auto idle = Pattern(204, 3);
	const auto indices = Pattern(12, 4);
	held.Write(1, 1, drawn.data(), Size(drawn), indices.data(), Size(indices));
	held.Write(2, 1, edge.data(), Size(edge), nullptr, 0);
	held.Write(3, 1, idle.data(), Size(idle), indices.data(), Size(indices));
	held.Mark_Drawn(3);
	for (int frame = 0; frame < 2; ++frame)
	{
		held.Next_Frame();
		held.Write(2, 1, edge.data(), Size(edge), nullptr, 0);
		held.Mark_Drawn(2);
	}
	for (int frame = 0; frame < 3; ++frame)
	{
		held.Next_Frame();
		held.Write(1, 1, drawn.data(), Size(drawn), indices.data(), Size(indices));
		held.Mark_Drawn(1);
	}
	held.Next_Frame();
	const HeldTrim trim = held.Trim(4);
	EXPECT_EQ(trim.arrays, 1u);
	EXPECT_EQ(trim.bytes, 216u);
	EXPECT_FALSE(held.Vertex_Buffer(3));
	EXPECT_FALSE(held.Index_Buffer(3));
	EXPECT_TRUE(held.Vertex_Buffer(2));
	EXPECT_EQ(Read_Held(*device, held.Vertex_Buffer(1), 0, Size(drawn)), drawn);
	EXPECT_EQ(Read_Held(*device, held.Vertex_Buffer(2), 0, Size(edge)), edge);
	EXPECT_EQ(held.Stats().arrays, 2u);
	EXPECT_EQ(held.Stats().heldBytes, 68u + 12u + 136u);
	EXPECT_EQ(held.Stats().trimmed, 1u);
	EXPECT_EQ(held.Stats().trimmedBytes, 216u);
	held.Next_Frame();
	EXPECT_EQ(held.Trim(4).arrays, 1u);
	EXPECT_FALSE(held.Vertex_Buffer(2));
	EXPECT_TRUE(held.Vertex_Buffer(1));
}

TEST(RenderHeldArrays, ATrimmedArrayComesBackCreatedWithTheCallersBytes)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto before = Pattern(68, 1);
	const auto after = Pattern(68, 9);
	const auto indices = Pattern(12, 3);
	const auto newIndices = Pattern(12, 7);
	held.Write(5, 1, before.data(), Size(before), indices.data(), Size(indices));
	held.Mark_Drawn(5);
	held.Next_Frame();
	EXPECT_EQ(held.Write(5, 1, after.data(), Size(after), newIndices.data(), Size(newIndices)).result, HeldWriteResult::Same);
	held.Next_Frame();
	EXPECT_EQ(held.Trim(0).arrays, 1u);
	EXPECT_EQ(held.Stats().arrays, 0u);
	EXPECT_EQ(held.Stats().heldBytes, 0u);
	const HeldWrite write = held.Write(5, 1, after.data(), Size(after), newIndices.data(), Size(newIndices));
	EXPECT_EQ(write.result, HeldWriteResult::Created);
	EXPECT_EQ(write.vertices.value, held.Vertex_Buffer(5).value);
	EXPECT_EQ(Read_Held(*device, write.vertices, 0, Size(after)), after);
	EXPECT_EQ(Read_Held(*device, write.indices, 0, Size(newIndices)), newIndices);
	EXPECT_EQ(held.Generation(5), 1u);
}

TEST(RenderHeldArrays, ATrimmedIndexOnlyArrayComesBackCreated)
{
	auto device = Make_Held_Device();
	ASSERT_TRUE(device);
	HeldArrays held(*device);
	const auto before = Pattern(24, 1);
	const auto after = Pattern(24, 5);
	held.Write(8, 2, nullptr, 0, before.data(), Size(before));
	held.Mark_Drawn(8);
	held.Next_Frame();
	held.Next_Frame();
	EXPECT_EQ(held.Trim(0).bytes, 24u);
	EXPECT_FALSE(held.Index_Buffer(8));
	const HeldWrite write = held.Write(8, 2, nullptr, 0, after.data(), Size(after));
	EXPECT_EQ(write.result, HeldWriteResult::Created);
	EXPECT_FALSE(write.vertices);
	EXPECT_EQ(Read_Held(*device, write.indices, 0, Size(after)), after);
}
