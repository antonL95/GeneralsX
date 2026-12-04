#include "RenderSkinStreams.h"

#include <cstring>

namespace Render
{

namespace
{
std::uint64_t Hash_Bytes(const std::uint8_t *data, std::size_t bytes)
{
	std::uint64_t hash = 14695981039346656037ull;
	for (std::size_t i = 0; i < bytes; ++i)
	{
		hash ^= data[i];
		hash *= 1099511628211ull;
	}
	return hash;
}

BufferId Create_Vertex_Buffer(Device &device, const std::uint8_t *data, std::uint32_t bytes)
{
	BufferDesc desc;
	desc.usage = BufferUsage::Vertex;
	desc.bytes = bytes;
	desc.initialData = data;
	return device.Create_Buffer(desc);
}
}

SkinLayoutInfo Skin_Layout_Info(SkinLayout layout)
{
	switch (layout)
	{
	case SkinLayout::Dx8:
		return {44, 24};
	case SkinLayout::Effect:
		return {68, 48};
	}
	return {};
}

void Split_Skin(SkinLayout layout, const void *vertices, std::uint32_t vertexCount, std::uint8_t *pose, std::uint8_t *fixed)
{
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	const auto *source = static_cast<const std::uint8_t *>(vertices);
	for (std::uint32_t vertex = 0; vertex < vertexCount; ++vertex)
	{
		std::memcpy(pose + vertex * info.poseBytes, source + vertex * info.stride, info.poseBytes);
		std::memcpy(fixed + vertex * info.staticBytes(), source + vertex * info.stride + info.poseBytes, info.staticBytes());
	}
}

void Join_Skin(SkinLayout layout, const std::uint8_t *pose, const std::uint8_t *fixed, std::uint32_t vertexCount, void *vertices)
{
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	auto *destination = static_cast<std::uint8_t *>(vertices);
	for (std::uint32_t vertex = 0; vertex < vertexCount; ++vertex)
	{
		std::memcpy(destination + vertex * info.stride, pose + vertex * info.poseBytes, info.poseBytes);
		std::memcpy(destination + vertex * info.stride + info.poseBytes, fixed + vertex * info.staticBytes(), info.staticBytes());
	}
}

SkinStreams::SkinStreams(Device &device) : Layer(device) {}

SkinStreams::~SkinStreams()
{
	for (auto &entry : Poses)
		Layer.Release_Buffer(entry.second.buffer);
	for (auto &entry : Statics)
		Layer.Release_Buffer(entry.second.buffer);
}

void SkinStreams::Next_Frame()
{
	++Frame;
}

SkinWrite SkinStreams::Write(std::uint64_t instance, std::uint64_t model, SkinLayout layout, const void *vertices,
	std::uint32_t vertexCount)
{
	SkinWrite outcome;
	++Totals.writes;
	const SkinLayoutInfo info = Skin_Layout_Info(layout);
	if (vertices == nullptr || vertexCount == 0 || info.stride == 0)
	{
		++Totals.failed;
		return outcome;
	}
	const std::uint32_t poseBytes = vertexCount * info.poseBytes;
	const std::uint32_t staticBytes = vertexCount * info.staticBytes();
	PoseScratch.resize(poseBytes);
	StaticScratch.resize(staticBytes);
	Split_Skin(layout, vertices, vertexCount, PoseScratch.data(), StaticScratch.data());
	const std::uint64_t poseHash = Hash_Bytes(PoseScratch.data(), poseBytes);
	const std::uint64_t staticHash = Hash_Bytes(StaticScratch.data(), staticBytes);

	StaticEntry &fixed = Statics[{model, layout}];
	if (fixed.buffer && fixed.vertexCount != vertexCount)
	{
		Release(fixed.buffer, std::uint64_t(fixed.vertexCount) * info.staticBytes());
		--Totals.staticBuffers;
		fixed = StaticEntry{};
	}
	if (!fixed.buffer)
	{
		fixed.buffer = Create_Vertex_Buffer(Layer, StaticScratch.data(), staticBytes);
		if (!fixed.buffer)
		{
			Statics.erase({model, layout});
			++Totals.failed;
			return outcome;
		}
		fixed.vertexCount = vertexCount;
		fixed.hash = staticHash;
		++Totals.staticCreated;
		++Totals.staticBuffers;
		Totals.heldBytes += staticBytes;
	}
	else if (fixed.hash != staticHash)
		++Totals.staticChanged;
	outcome.fixed = fixed.buffer;

	PoseEntry &pose = Poses[{instance, layout}];
	if (pose.buffer && pose.vertexCount != vertexCount)
	{
		Release(pose.buffer, std::uint64_t(pose.vertexCount) * info.poseBytes);
		--Totals.poseBuffers;
		pose = PoseEntry{};
	}
	if (!pose.buffer)
	{
		pose.buffer = Create_Vertex_Buffer(Layer, PoseScratch.data(), poseBytes);
		if (!pose.buffer)
		{
			Poses.erase({instance, layout});
			++Totals.failed;
			return outcome;
		}
		pose.vertexCount = vertexCount;
		pose.hash = poseHash;
		pose.writtenFrame = Frame;
		++Totals.poseBuffers;
		Totals.heldBytes += poseBytes;
		++Totals.written;
		outcome.result = SkinWriteResult::Written;
		outcome.pose = pose.buffer;
		return outcome;
	}
	outcome.pose = pose.buffer;
	if (pose.hash == poseHash)
	{
		++Totals.rewriteSame;
		outcome.result = SkinWriteResult::RewriteSame;
		return outcome;
	}
	if (pose.writtenFrame == Frame && pose.drawnFrame == Frame)
	{
		outcome.transient = Layer.Allocate_Transient(BufferUsage::Vertex, poseBytes);
		if (!outcome.transient)
		{
			++Totals.failed;
			outcome.result = SkinWriteResult::Failed;
			return outcome;
		}
		std::memcpy(outcome.transient.cpu, PoseScratch.data(), poseBytes);
		++Totals.fallback;
		Totals.fallbackBytes += poseBytes;
		outcome.result = SkinWriteResult::Fallback;
		return outcome;
	}
	const bool sameFrame = pose.writtenFrame == Frame;
	Layer.Update_Buffer(pose.buffer, 0, PoseScratch.data(), poseBytes);
	pose.hash = poseHash;
	pose.writtenFrame = Frame;
	Totals.uploadedBytes += poseBytes;
	if (sameFrame)
	{
		++Totals.rewrittenBeforeDraw;
		outcome.result = SkinWriteResult::RewrittenBeforeDraw;
	}
	else
	{
		++Totals.written;
		outcome.result = SkinWriteResult::Written;
	}
	return outcome;
}

void SkinStreams::Mark_Drawn(std::uint64_t instance, SkinLayout layout)
{
	const auto found = Poses.find({instance, layout});
	if (found != Poses.end())
		found->second.drawnFrame = Frame;
}

void SkinStreams::Release_Instance(std::uint64_t instance)
{
	for (const SkinLayout layout : {SkinLayout::Dx8, SkinLayout::Effect})
	{
		const auto found = Poses.find({instance, layout});
		if (found == Poses.end())
			continue;
		Release(found->second.buffer, std::uint64_t(found->second.vertexCount) * Skin_Layout_Info(layout).poseBytes);
		--Totals.poseBuffers;
		Poses.erase(found);
	}
}

void SkinStreams::Release_Model(std::uint64_t model)
{
	for (const SkinLayout layout : {SkinLayout::Dx8, SkinLayout::Effect})
	{
		const auto found = Statics.find({model, layout});
		if (found == Statics.end())
			continue;
		Release(found->second.buffer, std::uint64_t(found->second.vertexCount) * Skin_Layout_Info(layout).staticBytes());
		--Totals.staticBuffers;
		Statics.erase(found);
	}
}

BufferId SkinStreams::Pose_Buffer(std::uint64_t instance, SkinLayout layout) const
{
	const auto found = Poses.find({instance, layout});
	return found == Poses.end() ? BufferId{} : found->second.buffer;
}

BufferId SkinStreams::Static_Buffer(std::uint64_t model, SkinLayout layout) const
{
	const auto found = Statics.find({model, layout});
	return found == Statics.end() ? BufferId{} : found->second.buffer;
}

void SkinStreams::Release(BufferId buffer, std::uint64_t bytes)
{
	Layer.Release_Buffer(buffer);
	Totals.heldBytes -= bytes;
}

}
