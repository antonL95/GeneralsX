#include "LayerRadarTextures.h"

#include <cstring>
#include <limits>

namespace RetailFX
{
namespace
{

bool Supports_Radar_Format(RadarLayer layer, Render::LegacyFormat format)
{
	using Render::LegacyFormat;
	if (layer == RadarLayer::Terrain)
		return format == LegacyFormat::R8G8B8 || format == LegacyFormat::X8R8G8B8 ||
			format == LegacyFormat::R5G6B5 || format == LegacyFormat::X1R5G5B5;
	return format == LegacyFormat::A8R8G8B8 || format == LegacyFormat::A4R4G4B4;
}

}

LayerRadarTextures::~LayerRadarTextures()
{
	for (const auto &image : m_images)
		if (image.texture)
			m_device.Release_Texture(image.texture);
}

bool LayerRadarTextures::Configure(RadarLayer layer, std::uint32_t width, std::uint32_t height, Render::LegacyFormat format)
{
	using namespace Render;
	const auto index = static_cast<std::size_t>(layer);
	constexpr auto maxBytes = std::numeric_limits<std::uint32_t>::max();
	if (index >= m_images.size() || !width || !height || width > maxBytes / 4 ||
		height > maxBytes / (width * 4) || !Supports_Radar_Format(layer, format))
		return false;
	auto &image = m_images[index];
	if (image.desc.width == width && image.desc.height == height && image.format == format)
		return true;
	image.pixels.assign(std::size_t(width) * height * Source_Bytes_Per_Element(format), 0);
	image.desc.width = width;
	image.desc.height = height;
	image.desc.format = PixelFormat::BGRA8;
	image.desc.usage = TextureUsage::Sampled | TextureUsage::CopyDestination | TextureUsage::CopySource;
	image.desc.label = "radar image";
	image.format = format;
	image.dirty = DirtyRectAccumulator::From_Texture_Source(image.desc, format);
	image.dirty.Mark_All();
	return true;
}

bool LayerRadarTextures::Write(RadarLayer layer, const Render::TextureRegion &region,
	std::uint32_t rowPitch, std::span<const std::uint8_t> pixels)
{
	const auto index = static_cast<std::size_t>(layer);
	if (index >= m_images.size())
		return false;
	auto &image = m_images[index];
	if (image.pixels.empty() || !region.width || !region.height || region.x >= image.desc.width || region.y >= image.desc.height ||
		region.width > image.desc.width - region.x || region.height > image.desc.height - region.y)
		return false;

	const auto bytes = Render::Source_Bytes_Per_Element(image.format);
	const auto rowBytes = region.width * bytes;
	if (rowPitch < rowBytes || std::uint64_t(region.height - 1) * rowPitch + rowBytes > pixels.size() ||
		!image.dirty.Mark_Region(region))
		return false;

	const auto destinationPitch = image.desc.width * bytes;
	auto *destination = image.pixels.data() + std::size_t(region.y) * destinationPitch + region.x * bytes;
	for (std::uint32_t row = 0; row < region.height; ++row)
		std::memcpy(destination + std::size_t(row) * destinationPitch, pixels.data() + std::size_t(row) * rowPitch, rowBytes);
	return true;
}

bool LayerRadarTextures::Prepare_Before_Overlay(bool generatedTerrain, RadarShroud shroud, std::string &error)
{
	error.clear();
	return Prepare_Sampler(error) && (!generatedTerrain || Prepare_Image(RadarLayer::Terrain, error)) &&
		Prepare_Image(RadarLayer::Objects, error) &&
		(shroud == RadarShroud::Hidden || Prepare_Image(RadarLayer::Shroud, error));
}

bool LayerRadarTextures::Prepare_Source(RadarLayer layer, std::string &error)
{
	error.clear();
	if (static_cast<std::size_t>(layer) >= m_images.size())
	{
		error = "invalid radar layer";
		return false;
	}
	return Prepare_Sampler(error) && Prepare_Image(layer, error);
}

bool LayerRadarTextures::Prepare_Sampler(std::string &error)
{
	using namespace Render;
	if (!m_sampler)
	{
		SamplerDesc sampler;
		sampler.addressU = sampler.addressV = AddressMode::Clamp;
		sampler.minFilter = sampler.magFilter = Filter::Linear;
		sampler.mipFilter = MipFilter::None;
		m_sampler = m_device.Create_Sampler(sampler);
		if (!m_sampler)
		{
			error = "Could not create the radar sampler";
			return false;
		}
	}
	return true;
}

bool LayerRadarTextures::Prepare_Image(RadarLayer layer, std::string &error)
{
	using namespace Render;
	auto &image = m_images[static_cast<std::size_t>(layer)];
	const auto maxTextureSize = m_device.Caps().maxTextureSize;
	if (image.pixels.empty() || image.desc.width > maxTextureSize || image.desc.height > maxTextureSize)
	{
		error = "Radar image has no supported extent";
		return false;
	}
	if (image.dirty.Empty())
		return true;
	if (!image.texture || image.textureWidth != image.desc.width || image.textureHeight != image.desc.height)
	{
		const auto texture = m_device.Create_Texture(image.desc);
		if (!texture)
		{
			error = "Could not allocate the radar image";
			return false;
		}
		if (image.texture)
			m_device.Release_Texture(image.texture);
		image.texture = texture;
		image.textureWidth = image.desc.width;
		image.textureHeight = image.desc.height;
	}

	const SourceSubresourcePitch pitch{image.desc.width * Source_Bytes_Per_Element(image.format), 0};
	std::vector<DirtyUploadRegion> uploads;
	if (!image.dirty.Build_Upload_Regions(image.format, uploads, &pitch, 1, false, &error))
		return false;
	for (const auto &upload : uploads)
	{
		std::vector<std::uint8_t> expanded(upload.destinationLayout.totalBytes);
		ConvertSubresourceDesc conversion;
		conversion.sourceFormat = image.format;
		conversion.width = upload.region.width;
		conversion.height = upload.region.height;
		conversion.source = image.pixels.data() + upload.sourceByteOffset;
		conversion.sourceRowPitch = pitch.rowPitch;
		conversion.destination = expanded.data();
		conversion.destinationRowPitch = upload.destinationLayout.rowBytes;
		if (!Convert_Subresource(conversion))
		{
			error = "Could not expand radar pixels to BGRA8";
			return false;
		}
		m_device.Upload_Texture(image.texture, upload.region, expanded.data(), conversion.destinationRowPitch, 0);
	}
	image.dirty.Clear();
	return true;
}

Render::TextureId LayerRadarTextures::Texture(RadarLayer layer) const
{
	const auto index = static_cast<std::size_t>(layer);
	if (index >= m_images.size())
		return {};
	const auto &image = m_images[index];
	return image.dirty.Empty() ? image.texture : Render::TextureId{};
}

bool LayerRadarTextures::Draw_Images(Render::TextureId mapArt, Render::SamplerId mapArtSampler, RadarShroud shroud,
	const std::function<bool(const RadarImage &)> &draw) const
{
	const bool hasShroud = shroud != RadarShroud::Hidden;
	const RadarImage terrain = mapArt ? RadarImage{mapArt, mapArtSampler, false, false} :
		RadarImage{Texture(RadarLayer::Terrain), m_sampler, true, false};
	const RadarImage objects{Texture(RadarLayer::Objects), m_sampler, true, false};
	const RadarImage fog{Texture(RadarLayer::Shroud), m_sampler, true, shroud == RadarShroud::Multiply};
	if (!draw || !terrain.texture || !terrain.sampler || !objects.texture || !objects.sampler ||
		(hasShroud && (!fog.texture || !fog.sampler)))
		return false;
	return draw(terrain) && draw(objects) && (!hasShroud || draw(fog));
}

}
