#include "RenderTextureDesc.h"

#include <algorithm>

namespace Render
{
namespace
{
constexpr std::uint32_t CubeFaceCount = 6;

void Set_Error(std::string *error, const std::string &message)
{
	if (error)
		*error = message;
}

std::uint64_t Align_Up(std::uint64_t value, std::uint32_t alignment)
{
	if (alignment <= 1)
		return value;
	const std::uint64_t a = alignment;
	return ((value + a - 1) / a) * a;
}
}

std::uint32_t Resolve_Mip_Levels(TextureKind kind, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	std::uint32_t requestedLevels)
{
	const std::uint32_t mipDepth = kind == TextureKind::Volume ? depth : 1;
	const std::uint32_t maxLevels = Mip_Level_Count(width, height, mipDepth);
	if (maxLevels == 0)
		return 0;
	if (requestedLevels == 0)
		return maxLevels;
	return std::min(requestedLevels, maxLevels);
}

std::uint32_t Resolve_Mip_Levels(TextureKind kind, std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	MipCountType mipCount)
{
	return Resolve_Mip_Levels(kind, width, height, depth, static_cast<std::uint32_t>(mipCount));
}

bool Is_Direct_Copy_Format(LegacyFormat format, bool hasColorKey, bool packed16)
{
	if (packed16 && !hasColorKey &&
		(format == LegacyFormat::A1R5G5B5 || format == LegacyFormat::X1R5G5B5 || format == LegacyFormat::R5G6B5))
		return true;
	switch (format)
	{
	case LegacyFormat::A8R8G8B8:
		return !hasColorKey;
	case LegacyFormat::A8:
	case LegacyFormat::V8U8:
	case LegacyFormat::R32Float:
	case LegacyFormat::DXT1:
	case LegacyFormat::DXT2:
	case LegacyFormat::DXT3:
	case LegacyFormat::DXT4:
	case LegacyFormat::DXT5:
		return true;
	default:
		return false;
	}
}

bool Build_Texture_Plan(const TextureRequest &request, const Capabilities &caps, TexturePlan &out, std::string *error)
{
	out = TexturePlan{};

	if (request.width == 0 || request.height == 0)
	{
		Set_Error(error, "Texture width and height must be non-zero");
		return false;
	}
	if (request.kind == TextureKind::Texture2D && request.depth != 1)
	{
		Set_Error(error, "Texture2D depth must be 1");
		return false;
	}
	if (request.kind == TextureKind::Cube && (request.width != request.height || request.depth != 1))
	{
		Set_Error(error, "Cube texture must be square with depth 1");
		return false;
	}
	if (request.kind == TextureKind::Volume && request.depth == 0)
	{
		Set_Error(error, "Volume texture depth must be non-zero");
		return false;
	}
	if (caps.maxTextureSize > 0)
	{
		const bool exceedsWidth = request.width > caps.maxTextureSize;
		const bool exceedsHeight = request.height > caps.maxTextureSize;
		const bool exceedsDepth = request.kind == TextureKind::Volume && request.depth > caps.maxTextureSize;
		if (exceedsWidth || exceedsHeight || exceedsDepth)
		{
			Set_Error(error, "Texture dimensions exceed device maxTextureSize");
			return false;
		}
	}
	if (request.samples == 0)
	{
		Set_Error(error, "Texture sample count must be at least 1");
		return false;
	}
	if (request.samples > 1)
	{
		if (request.kind != TextureKind::Texture2D)
		{
			Set_Error(error, "Multisampled textures must be Texture2D");
			return false;
		}
		if (request.role != TextureRole::RenderTarget && request.role != TextureRole::DepthTarget)
		{
			Set_Error(error, "Multisampled textures must be RenderTarget or DepthTarget");
			return false;
		}
		if (request.requestedLevels > 1)
		{
			Set_Error(error, "Multisampled textures cannot have multiple mip levels");
			return false;
		}
	}

	if (request.legacyFormat == LegacyFormat::Unknown)
	{
		Set_Error(error, "Texture legacy format is Unknown");
		return false;
	}

	const bool isDepth = Is_Depth_Format(request.legacyFormat);
	const bool isCompressed = Is_Block_Compressed(request.legacyFormat);
	const TargetFormatInfo targetInfo =
		Target_Format_Info(request.legacyFormat, caps.depth24Stencil8, request.hasColorKey, caps.packed16);
	if (targetInfo.format == PixelFormat::Undefined)
	{
		Set_Error(error, "Texture legacy format does not map to a valid PixelFormat");
		return false;
	}
	if (isCompressed && !caps.bcTextures)
	{
		Set_Error(error, "Block-compressed texture requested on device without BC texture support");
		return false;
	}

	TextureUsage usage = static_cast<TextureUsage>(0);
	bool requiresUpload = false;
	bool cpuWrittenEveryFrame = false;

	switch (request.role)
	{
	case TextureRole::Sampled:
		if (isDepth)
		{
			Set_Error(error, "Depth format cannot be created with Sampled role");
			return false;
		}
		usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
		if (request.copySource)
			usage = usage | TextureUsage::CopySource;
		requiresUpload = true;
		break;

	case TextureRole::CpuDynamic:
		if (isDepth)
		{
			Set_Error(error, "Depth format cannot be created with CpuDynamic role");
			return false;
		}
		usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
		if (request.copySource)
			usage = usage | TextureUsage::CopySource;
		requiresUpload = true;
		cpuWrittenEveryFrame = true;
		break;

	case TextureRole::RenderTarget:
		if (isDepth)
		{
			Set_Error(error, "Depth format cannot be created with RenderTarget role");
			return false;
		}
		if (isCompressed)
		{
			Set_Error(error, "Block-compressed format cannot be a RenderTarget");
			return false;
		}
		if (request.kind == TextureKind::Volume)
		{
			Set_Error(error, "Volume textures cannot be created with RenderTarget role");
			return false;
		}
		usage = TextureUsage::ColorTarget;
		if (request.sampled)
			usage = usage | TextureUsage::Sampled;
		if (request.copySource)
			usage = usage | TextureUsage::CopySource;
		if (request.copyDestination)
			usage = usage | TextureUsage::CopyDestination;
		break;

	case TextureRole::DepthTarget:
		if (!isDepth)
		{
			Set_Error(error, "Non-depth format cannot be created with DepthTarget role");
			return false;
		}
		if (request.kind != TextureKind::Texture2D)
		{
			Set_Error(error, "DepthTarget must be Texture2D");
			return false;
		}
		if (request.hasColorKey)
		{
			Set_Error(error, "Color key is invalid for DepthTarget");
			return false;
		}
		usage = TextureUsage::DepthTarget;
		if (request.sampled)
			usage = usage | TextureUsage::Sampled;
		if (request.copySource)
			usage = usage | TextureUsage::CopySource;
		if (request.copyDestination)
			usage = usage | TextureUsage::CopyDestination;
		break;
	}

	const std::uint32_t levelCount = request.samples > 1 ? 1u
		: Resolve_Mip_Levels(request.kind, request.width, request.height, request.depth, request.requestedLevels);
	if (levelCount == 0)
	{
		Set_Error(error, "Resolved mip level count is zero");
		return false;
	}

	out.desc.kind = request.kind;
	out.desc.format = targetInfo.format;
	out.desc.width = request.width;
	out.desc.height = request.height;
	out.desc.depth = request.kind == TextureKind::Volume ? request.depth : 1;
	out.desc.levels = levelCount;
	out.desc.samples = request.samples;
	out.desc.usage = usage;
	out.desc.label = request.label;

	out.sourceFormat = request.legacyFormat;
	out.premultipliedAlpha = targetInfo.premultipliedAlpha;
	out.blockCompressed = isCompressed;
	out.depthFormat = isDepth;
	out.requiresUpload = requiresUpload;
	out.cpuWrittenEveryFrame = cpuWrittenEveryFrame;
	out.requiresCpuConversion = requiresUpload && !Is_Direct_Copy_Format(request.legacyFormat, request.hasColorKey, caps.packed16);

	const bool directCopy = !isDepth && Is_Direct_Copy_Format(request.legacyFormat, request.hasColorKey, caps.packed16);
	const std::uint32_t alignment = request.stagingAlignment == 0 ? 1u : request.stagingAlignment;
	std::uint64_t stagingCursor = 0;

	out.levels.reserve(levelCount);
	for (std::uint32_t level = 0; level < levelCount; ++level)
	{
		LevelConversionPlan lp;
		lp.level = level;
		lp.width = Mip_Extent(request.width, level);
		lp.height = Mip_Extent(request.height, level);
		lp.depth = request.kind == TextureKind::Volume ? Mip_Extent(request.depth, level) : 1;
		lp.slices = request.kind == TextureKind::Cube ? CubeFaceCount : 1;
		lp.directCopy = directCopy;
		lp.blockCompressed = isCompressed;

		if (!isDepth)
		{
			const std::uint32_t layoutDepth = request.kind == TextureKind::Cube ? CubeFaceCount : lp.depth;
			lp.sourceLayout = Compute_Source_Layout(request.legacyFormat, lp.width, lp.height, layoutDepth);
			lp.destinationLayout = Compute_Destination_Layout(targetInfo.format, lp.width, lp.height, layoutDepth);
			if (requiresUpload)
			{
				stagingCursor = Align_Up(stagingCursor, alignment);
				lp.stagingOffset = stagingCursor;
				stagingCursor += lp.destinationLayout.totalBytes;
			}
			out.totalSourceBytes += lp.sourceLayout.totalBytes;
			out.totalDestinationBytes += lp.destinationLayout.totalBytes;
		}
		out.levels.push_back(lp);
	}
	out.totalStagingBytes = stagingCursor;
	return true;
}

TextureRegion Make_Level_Upload_Region(const LevelConversionPlan &plan, std::uint32_t slice)
{
	TextureRegion region;
	region.level = plan.level;
	region.slice = slice;
	region.x = 0;
	region.y = 0;
	region.z = 0;
	region.width = plan.width;
	region.height = plan.height;
	region.depth = plan.depth;
	return region;
}

ConvertMipChainDesc Make_Mip_Chain_Desc(const TexturePlan &plan, const MipLevelData *levels,
	const ConvertOptions &options)
{
	ConvertMipChainDesc desc;
	desc.kind = plan.desc.kind;
	desc.sourceFormat = plan.sourceFormat;
	desc.baseWidth = plan.desc.width;
	desc.baseHeight = plan.desc.height;
	desc.baseDepth = plan.desc.depth;
	desc.levelCount = plan.desc.levels;
	desc.levels = levels;
	desc.options = options;
	return desc;
}
}
