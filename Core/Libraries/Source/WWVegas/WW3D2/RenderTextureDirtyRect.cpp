#include "RenderTextureDirtyRect.h"

#include <algorithm>
#include <limits>

namespace Render
{
namespace
{
constexpr std::uint32_t CubeFaceCount = 6;
constexpr std::uint32_t BlockDimension = 4;

void Set_Error(std::string *error, const std::string &message)
{
	if (error)
		*error = message;
}

std::uint64_t Box_Volume(std::uint32_t x0, std::uint32_t y0, std::uint32_t z0, std::uint32_t x1, std::uint32_t y1,
	std::uint32_t z1)
{
	return static_cast<std::uint64_t>(x1 - x0) * static_cast<std::uint64_t>(y1 - y0) *
		static_cast<std::uint64_t>(z1 - z0);
}
}

DirtyRectAccumulator::DirtyRectAccumulator(const DirtyRectConfig &config)
{
	Reset(config);
}

DirtyRectAccumulator DirtyRectAccumulator::From_Texture_Desc(const TextureDesc &desc,
	std::size_t maxRectsPerSubresource)
{
	DirtyRectConfig cfg;
	cfg.kind = desc.kind;
	cfg.width = desc.width;
	cfg.height = desc.height;
	cfg.depth = desc.depth;
	cfg.levels = desc.levels;
	cfg.blockCompressed = Is_Block_Compressed(desc.format);
	cfg.maxRectsPerSubresource = maxRectsPerSubresource;
	return DirtyRectAccumulator(cfg);
}

DirtyRectAccumulator DirtyRectAccumulator::From_Texture_Source(const TextureDesc &desc, LegacyFormat sourceFormat,
	std::size_t maxRectsPerSubresource)
{
	DirtyRectAccumulator accumulator = From_Texture_Desc(desc, maxRectsPerSubresource);
	if (Is_Block_Compressed(sourceFormat) && !accumulator.config_.blockCompressed)
	{
		DirtyRectConfig cfg = accumulator.config_;
		cfg.blockCompressed = true;
		accumulator.Reset(cfg);
	}
	return accumulator;
}

void DirtyRectAccumulator::Reset(const DirtyRectConfig &config)
{
	config_ = config;
	if (config_.maxRectsPerSubresource == 0)
		config_.maxRectsPerSubresource = 1;
	subresources_.clear();
	valid_ = false;

	if (config_.width == 0 || config_.height == 0 || config_.levels == 0)
		return;
	if (config_.kind == TextureKind::Texture2D && config_.depth != 1)
		return;
	if (config_.kind == TextureKind::Cube && (config_.width != config_.height || config_.depth != 1))
		return;
	if (config_.kind == TextureKind::Volume && config_.depth == 0)
		return;

	const std::uint32_t maxLevels = Mip_Level_Count(config_.width, config_.height,
		config_.kind == TextureKind::Volume ? config_.depth : 1);
	if (config_.levels > maxLevels)
		return;

	valid_ = true;
	subresources_.resize(static_cast<std::size_t>(config_.levels) * Slice_Count());
}

void DirtyRectAccumulator::Clear()
{
	for (auto &boxes : subresources_)
		boxes.clear();
}

bool DirtyRectAccumulator::Empty() const
{
	for (const auto &boxes : subresources_)
	{
		if (!boxes.empty())
			return false;
	}
	return true;
}

std::size_t DirtyRectAccumulator::Region_Count() const
{
	std::size_t count = 0;
	for (const auto &boxes : subresources_)
		count += boxes.size();
	return count;
}

std::uint32_t DirtyRectAccumulator::Slice_Count() const
{
	return config_.kind == TextureKind::Cube ? CubeFaceCount : 1u;
}

std::size_t DirtyRectAccumulator::Subresource_Index(std::uint32_t level, std::uint32_t slice) const
{
	return static_cast<std::size_t>(level) * Slice_Count() + slice;
}

void DirtyRectAccumulator::Insert_Box(std::vector<Box> &boxes, Box candidate) const
{
	const auto contains = [](const Box &a, const Box &b)
	{
		return a.x0 <= b.x0 && b.x1 <= a.x1 && a.y0 <= b.y0 && b.y1 <= a.y1 && a.z0 <= b.z0 && b.z1 <= a.z1;
	};
	const auto overlaps = [](const Box &a, const Box &b)
	{
		return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1 && a.z0 < b.z1 && b.z0 < a.z1;
	};
	const auto flushAdjacent = [](const Box &a, const Box &b)
	{
		const bool adjX = (a.x1 == b.x0 || b.x1 == a.x0) && a.y0 == b.y0 && a.y1 == b.y1 && a.z0 == b.z0 &&
			a.z1 == b.z1;
		const bool adjY = (a.y1 == b.y0 || b.y1 == a.y0) && a.x0 == b.x0 && a.x1 == b.x1 && a.z0 == b.z0 &&
			a.z1 == b.z1;
		const bool adjZ = (a.z1 == b.z0 || b.z1 == a.z0) && a.x0 == b.x0 && a.x1 == b.x1 && a.y0 == b.y0 &&
			a.y1 == b.y1;
		return adjX || adjY || adjZ;
	};
	const auto mergeBoxes = [](const Box &a, const Box &b)
	{
		return Box{
			std::min(a.x0, b.x0),
			std::min(a.y0, b.y0),
			std::min(a.z0, b.z0),
			std::max(a.x1, b.x1),
			std::max(a.y1, b.y1),
			std::max(a.z1, b.z1)
		};
	};

	if (config_.maxRectsPerSubresource <= 1)
	{
		if (boxes.empty())
			boxes.push_back(candidate);
		else
			boxes[0] = mergeBoxes(boxes[0], candidate);
		return;
	}

	const auto absorbAndInsert = [&](Box current)
	{
		bool merged = true;
		while (merged)
		{
			merged = false;
			for (std::size_t i = 0; i < boxes.size(); ++i)
			{
				if (contains(boxes[i], current))
					return;
				if (contains(current, boxes[i]) || overlaps(current, boxes[i]) || flushAdjacent(current, boxes[i]))
				{
					current = mergeBoxes(current, boxes[i]);
					boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(i));
					merged = true;
					break;
				}
			}
		}
		boxes.push_back(current);
	};

	absorbAndInsert(candidate);

	while (boxes.size() > config_.maxRectsPerSubresource)
	{
		std::size_t bestI = 0;
		std::size_t bestJ = 1;
		std::uint64_t bestWaste = std::numeric_limits<std::uint64_t>::max();
		std::uint64_t bestUnionVol = std::numeric_limits<std::uint64_t>::max();

		for (std::size_t i = 0; i < boxes.size(); ++i)
		{
			const std::uint64_t volI = Box_Volume(boxes[i].x0, boxes[i].y0, boxes[i].z0, boxes[i].x1, boxes[i].y1,
				boxes[i].z1);
			for (std::size_t j = i + 1; j < boxes.size(); ++j)
			{
				const Box u = mergeBoxes(boxes[i], boxes[j]);
				const std::uint64_t volU = Box_Volume(u.x0, u.y0, u.z0, u.x1, u.y1, u.z1);
				const std::uint64_t volJ = Box_Volume(boxes[j].x0, boxes[j].y0, boxes[j].z0, boxes[j].x1, boxes[j].y1,
					boxes[j].z1);
				const std::uint64_t combined = volI + volJ;
				const std::uint64_t waste = volU > combined ? (volU - combined) : 0;
				if (waste < bestWaste || (waste == bestWaste && volU < bestUnionVol))
				{
					bestWaste = waste;
					bestUnionVol = volU;
					bestI = i;
					bestJ = j;
				}
			}
		}

		const Box combined = mergeBoxes(boxes[bestI], boxes[bestJ]);
		boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(bestJ));
		boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(bestI));
		absorbAndInsert(combined);
	}
}

bool DirtyRectAccumulator::Mark_Rect(std::uint32_t level, std::uint32_t x, std::uint32_t y, std::uint32_t width,
	std::uint32_t height, std::uint32_t slice, std::uint32_t z, std::uint32_t depth)
{
	if (!valid_ || level >= config_.levels || slice >= Slice_Count())
		return false;
	if (width == 0 || height == 0 || depth == 0)
		return false;

	const std::uint32_t levelW = Mip_Extent(config_.width, level);
	const std::uint32_t levelH = Mip_Extent(config_.height, level);
	const std::uint32_t levelD = config_.kind == TextureKind::Volume ? Mip_Extent(config_.depth, level) : 1u;

	if (x >= levelW || y >= levelH || z >= levelD)
		return false;

	Box box;
	box.x0 = x;
	box.y0 = y;
	box.z0 = z;
	box.x1 = x + std::min(width, levelW - x);
	box.y1 = y + std::min(height, levelH - y);
	box.z1 = z + std::min(depth, levelD - z);

	if (config_.blockCompressed)
	{
		box.x0 = (box.x0 / BlockDimension) * BlockDimension;
		box.y0 = (box.y0 / BlockDimension) * BlockDimension;
		const std::uint64_t alignedX1 = ((static_cast<std::uint64_t>(box.x1) + BlockDimension - 1) / BlockDimension) *
			BlockDimension;
		const std::uint64_t alignedY1 = ((static_cast<std::uint64_t>(box.y1) + BlockDimension - 1) / BlockDimension) *
			BlockDimension;
		box.x1 = static_cast<std::uint32_t>(std::min<std::uint64_t>(levelW, alignedX1));
		box.y1 = static_cast<std::uint32_t>(std::min<std::uint64_t>(levelH, alignedY1));
	}

	Insert_Box(subresources_[Subresource_Index(level, slice)], box);
	return true;
}

bool DirtyRectAccumulator::Mark_Region(const TextureRegion &region)
{
	return Mark_Rect(region.level, region.x, region.y, region.width, region.height, region.slice, region.z,
		region.depth);
}

bool DirtyRectAccumulator::Mark_Full_Level(std::uint32_t level, std::uint32_t slice)
{
	if (!valid_ || level >= config_.levels || slice >= Slice_Count())
		return false;

	const std::uint32_t levelW = Mip_Extent(config_.width, level);
	const std::uint32_t levelH = Mip_Extent(config_.height, level);
	const std::uint32_t levelD = config_.kind == TextureKind::Volume ? Mip_Extent(config_.depth, level) : 1u;

	auto &boxes = subresources_[Subresource_Index(level, slice)];
	boxes.clear();
	boxes.push_back(Box{0, 0, 0, levelW, levelH, levelD});
	return true;
}

void DirtyRectAccumulator::Mark_All()
{
	if (!valid_)
		return;
	const std::uint32_t slices = Slice_Count();
	for (std::uint32_t level = 0; level < config_.levels; ++level)
	{
		for (std::uint32_t slice = 0; slice < slices; ++slice)
			Mark_Full_Level(level, slice);
	}
}

std::vector<TextureRegion> DirtyRectAccumulator::Regions() const
{
	std::vector<TextureRegion> out;
	if (!valid_)
		return out;

	const std::uint32_t slices = Slice_Count();
	for (std::uint32_t level = 0; level < config_.levels; ++level)
	{
		for (std::uint32_t slice = 0; slice < slices; ++slice)
		{
			auto sorted = subresources_[Subresource_Index(level, slice)];
			std::sort(sorted.begin(), sorted.end(), [](const Box &a, const Box &b)
			{
				if (a.z0 != b.z0)
					return a.z0 < b.z0;
				if (a.y0 != b.y0)
					return a.y0 < b.y0;
				return a.x0 < b.x0;
			});
			for (const auto &b : sorted)
			{
				TextureRegion region;
				region.level = level;
				region.slice = slice;
				region.x = b.x0;
				region.y = b.y0;
				region.z = b.z0;
				region.width = b.x1 - b.x0;
				region.height = b.y1 - b.y0;
				region.depth = b.z1 - b.z0;
				out.push_back(region);
			}
		}
	}
	return out;
}

std::vector<TextureRegion> DirtyRectAccumulator::Drain_Regions()
{
	std::vector<TextureRegion> out = Regions();
	Clear();
	return out;
}

bool DirtyRectAccumulator::Build_Upload_Regions(LegacyFormat sourceFormat, std::vector<DirtyUploadRegion> &out,
	const SourceSubresourcePitch *levelPitches, std::uint32_t levelPitchCount, bool hasColorKey,
	std::string *error) const
{
	out.clear();
	if (!valid_)
	{
		Set_Error(error, "DirtyRectAccumulator is not configured");
		return false;
	}
	if (sourceFormat == LegacyFormat::Unknown || Is_Depth_Format(sourceFormat))
	{
		Set_Error(error, "Dirty upload source format must be a non-depth LegacyFormat");
		return false;
	}
	const bool formatCompressed = Is_Block_Compressed(sourceFormat);
	if (formatCompressed != config_.blockCompressed)
	{
		Set_Error(error, "Source format block compression does not match accumulator configuration");
		return false;
	}
	const PixelFormat targetFormat = Target_Pixel_Format(sourceFormat, false, hasColorKey);
	if (targetFormat == PixelFormat::Undefined)
	{
		Set_Error(error, "Source format does not map to a valid PixelFormat");
		return false;
	}
	const std::uint32_t elementBytes = Source_Bytes_Per_Element(sourceFormat);
	if (elementBytes == 0)
	{
		Set_Error(error, "Source format has zero element byte size");
		return false;
	}

	const std::vector<TextureRegion> regions = Regions();
	out.reserve(regions.size());

	for (const TextureRegion &region : regions)
	{
		const std::uint32_t levelW = Mip_Extent(config_.width, region.level);
		const std::uint32_t levelH = Mip_Extent(config_.height, region.level);
		const std::uint32_t levelD = config_.kind == TextureKind::Volume ? Mip_Extent(config_.depth, region.level) : 1u;

		const SubresourceLayout fullLevelLayout = Compute_Source_Layout(sourceFormat, levelW, levelH, levelD);
		std::uint32_t rowPitch = fullLevelLayout.rowBytes;
		std::uint32_t slicePitch = fullLevelLayout.sliceBytes;

		if (levelPitches && region.level < levelPitchCount)
		{
			if (levelPitches[region.level].rowPitch != 0)
				rowPitch = levelPitches[region.level].rowPitch;
			if (levelPitches[region.level].slicePitch != 0)
				slicePitch = levelPitches[region.level].slicePitch;
			else
				slicePitch = static_cast<std::uint32_t>(static_cast<std::uint64_t>(rowPitch) * fullLevelLayout.rowCount);
		}

		if (rowPitch < fullLevelLayout.rowBytes)
		{
			Set_Error(error, "Source rowPitch is smaller than tightly packed level rowBytes");
			out.clear();
			return false;
		}
		const std::uint64_t minSlice = static_cast<std::uint64_t>(rowPitch) * fullLevelLayout.rowCount;
		if (levelD > 1 && slicePitch < minSlice)
		{
			Set_Error(error, "Source slicePitch is smaller than full level slice size");
			out.clear();
			return false;
		}

		const std::uint64_t rowOffset = formatCompressed ? (region.y / BlockDimension) : region.y;
		const std::uint64_t colOffset = formatCompressed ? (region.x / BlockDimension) : region.x;

		DirtyUploadRegion upload;
		upload.region = region;
		upload.sourceByteOffset = static_cast<std::uint64_t>(region.z) * slicePitch + rowOffset * rowPitch +
			colOffset * elementBytes;
		upload.sourceLayout = Compute_Source_Layout(sourceFormat, region.width, region.height, region.depth);
		upload.destinationLayout = Compute_Destination_Layout(targetFormat, region.width, region.height, region.depth);
		out.push_back(upload);
	}
	return true;
}
}
