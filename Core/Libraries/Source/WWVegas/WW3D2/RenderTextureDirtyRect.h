#pragma once

#include "RenderDevice.h"
#include "RenderTextureConvert.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Render
{
struct DirtyRectConfig
{
	TextureKind kind = TextureKind::Texture2D;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 1;
	std::uint32_t levels = 1;
	bool blockCompressed = false;
	std::size_t maxRectsPerSubresource = 8;
};

struct SourceSubresourcePitch
{
	std::uint32_t rowPitch = 0;
	std::uint32_t slicePitch = 0;
};

struct DirtyUploadRegion
{
	TextureRegion region;
	std::uint64_t sourceByteOffset = 0;
	SubresourceLayout sourceLayout;
	SubresourceLayout destinationLayout;
};

class DirtyRectAccumulator
{
public:
	DirtyRectAccumulator() = default;
	explicit DirtyRectAccumulator(const DirtyRectConfig &config);

	static DirtyRectAccumulator From_Texture_Desc(const TextureDesc &desc, std::size_t maxRectsPerSubresource = 8);
	static DirtyRectAccumulator From_Texture_Source(const TextureDesc &desc, LegacyFormat sourceFormat,
		std::size_t maxRectsPerSubresource = 8);

	void Reset(const DirtyRectConfig &config);
	void Clear();

	bool Is_Valid() const { return valid_; }
	bool Empty() const;
	std::size_t Region_Count() const;
	const DirtyRectConfig &Config() const { return config_; }

	bool Mark_Rect(std::uint32_t level, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
		std::uint32_t slice = 0, std::uint32_t z = 0, std::uint32_t depth = 1);
	bool Mark_Region(const TextureRegion &region);
	bool Mark_Full_Level(std::uint32_t level, std::uint32_t slice = 0);
	void Mark_All();

	std::vector<TextureRegion> Regions() const;
	std::vector<TextureRegion> Drain_Regions();

	bool Build_Upload_Regions(LegacyFormat sourceFormat, std::vector<DirtyUploadRegion> &out,
		const SourceSubresourcePitch *levelPitches = nullptr, std::uint32_t levelPitchCount = 0,
		bool hasColorKey = false, std::string *error = nullptr) const;

private:
	struct Box
	{
		std::uint32_t x0 = 0;
		std::uint32_t y0 = 0;
		std::uint32_t z0 = 0;
		std::uint32_t x1 = 0;
		std::uint32_t y1 = 0;
		std::uint32_t z1 = 0;
	};

	std::uint32_t Slice_Count() const;
	std::size_t Subresource_Index(std::uint32_t level, std::uint32_t slice) const;
	void Insert_Box(std::vector<Box> &boxes, Box candidate) const;

	DirtyRectConfig config_;
	bool valid_ = false;
	std::vector<std::vector<Box>> subresources_;
};
}
