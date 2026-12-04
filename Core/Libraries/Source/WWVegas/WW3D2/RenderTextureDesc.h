#pragma once

#include "RenderDevice.h"
#include "RenderTextureConvert.h"
#include "texturefilter.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Render
{
enum class TextureRole : std::uint8_t
{
	Sampled,
	RenderTarget,
	DepthTarget,
	CpuDynamic
};

struct TextureRequest
{
	TextureKind kind = TextureKind::Texture2D;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 1;
	std::uint32_t requestedLevels = 0;
	std::uint32_t samples = 1;
	LegacyFormat legacyFormat = LegacyFormat::Unknown;
	TextureRole role = TextureRole::Sampled;
	bool sampled = true;
	bool copySource = false;
	bool copyDestination = false;
	bool hasColorKey = false;
	std::uint32_t stagingAlignment = 16;
	const char *label = nullptr;
};

struct LevelConversionPlan
{
	std::uint32_t level = 0;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 1;
	std::uint32_t slices = 1;
	SubresourceLayout sourceLayout;
	SubresourceLayout destinationLayout;
	std::uint64_t stagingOffset = 0;
	bool directCopy = false;
	bool blockCompressed = false;
};

struct TexturePlan
{
	TextureDesc desc;
	LegacyFormat sourceFormat = LegacyFormat::Unknown;
	bool premultipliedAlpha = false;
	bool blockCompressed = false;
	bool depthFormat = false;
	bool requiresUpload = false;
	bool cpuWrittenEveryFrame = false;
	bool requiresCpuConversion = false;
	std::uint64_t totalSourceBytes = 0;
	std::uint64_t totalDestinationBytes = 0;
	std::uint64_t totalStagingBytes = 0;
	std::vector<LevelConversionPlan> levels;
};

std::uint32_t Resolve_Mip_Levels(TextureKind kind, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	std::uint32_t requestedLevels);
std::uint32_t Resolve_Mip_Levels(TextureKind kind, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	MipCountType mipCount);
bool Is_Direct_Copy_Format(LegacyFormat format, bool hasColorKey = false, bool packed16 = false, bool blockCompression = true);

bool Build_Texture_Plan(const TextureRequest &request, const Capabilities &caps, TexturePlan &out,
	std::string *error = nullptr);
TextureRegion Make_Level_Upload_Region(const LevelConversionPlan &plan, std::uint32_t slice = 0);
ConvertMipChainDesc Make_Mip_Chain_Desc(const TexturePlan &plan, const MipLevelData *levels,
	const ConvertOptions &options);
}
