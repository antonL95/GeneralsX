#pragma once

#include "RenderDevice.h"

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace Render
{

enum class SkinLayout : std::uint8_t
{
	Dx8,
	Effect
};

struct SkinLayoutInfo
{
	std::uint32_t stride = 0;
	std::uint32_t poseBytes = 0;
	std::uint32_t staticBytes() const { return stride - poseBytes; }
};

SkinLayoutInfo Skin_Layout_Info(SkinLayout layout);
void Split_Skin(SkinLayout layout, const void *vertices, std::uint32_t vertexCount, std::uint8_t *pose, std::uint8_t *fixed);
void Join_Skin(SkinLayout layout, const std::uint8_t *pose, const std::uint8_t *fixed, std::uint32_t vertexCount, void *vertices);

enum class SkinWriteResult : std::uint8_t
{
	Written,
	RewriteSame,
	RewrittenBeforeDraw,
	Fallback,
	Failed
};

struct SkinWrite
{
	SkinWriteResult result = SkinWriteResult::Failed;
	BufferId pose;
	BufferId fixed;
	TransientAllocation transient;
};

struct SkinStreamStats
{
	std::uint64_t writes = 0;
	std::uint64_t written = 0;
	std::uint64_t rewriteSame = 0;
	std::uint64_t rewrittenBeforeDraw = 0;
	std::uint64_t fallback = 0;
	std::uint64_t failed = 0;
	std::uint64_t staticCreated = 0;
	std::uint64_t staticChanged = 0;
	std::uint64_t uploadedBytes = 0;
	std::uint64_t fallbackBytes = 0;
	std::uint64_t poseBuffers = 0;
	std::uint64_t staticBuffers = 0;
	std::uint64_t heldBytes = 0;
};

class SkinStreams
{
public:
	explicit SkinStreams(Device &device);
	~SkinStreams();
	SkinStreams(const SkinStreams &) = delete;
	SkinStreams &operator=(const SkinStreams &) = delete;

	void Next_Frame();
	SkinWrite Write(std::uint64_t instance, std::uint64_t model, SkinLayout layout, const void *vertices, std::uint32_t vertexCount);
	void Mark_Drawn(std::uint64_t instance, SkinLayout layout);
	void Release_Instance(std::uint64_t instance);
	void Release_Model(std::uint64_t model);

	BufferId Pose_Buffer(std::uint64_t instance, SkinLayout layout) const;
	BufferId Static_Buffer(std::uint64_t model, SkinLayout layout) const;
	const SkinStreamStats &Stats() const { return Totals; }

private:
	struct PoseEntry
	{
		BufferId buffer;
		std::uint32_t vertexCount = 0;
		std::uint64_t hash = 0;
		std::uint64_t writtenFrame = 0;
		std::uint64_t drawnFrame = 0;
	};

	struct StaticEntry
	{
		BufferId buffer;
		std::uint32_t vertexCount = 0;
		std::uint64_t hash = 0;
	};

	using Key = std::pair<std::uint64_t, SkinLayout>;

	Device &Layer;
	std::uint64_t Frame = 1;
	std::map<Key, PoseEntry> Poses;
	std::map<Key, StaticEntry> Statics;
	std::vector<std::uint8_t> PoseScratch;
	std::vector<std::uint8_t> StaticScratch;
	SkinStreamStats Totals;

	void Release(BufferId buffer, std::uint64_t bytes);
};

}
