#include "LayerGlyphPage.h"

#include <cstring>
#include <limits>

namespace RetailFX
{
namespace
{
constexpr auto legacyFormat = Render::LegacyFormat::A4R4G4B4;
constexpr std::uint32_t packedBytes = 2;
constexpr std::uint32_t expandedBytes = 4;
}

LayerGlyphPage::LayerGlyphPage(Render::Device &device) : m_device(device)
{
	m_desc.format = Render::PixelFormat::BGRA8;
	m_desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination | Render::TextureUsage::CopySource;
	m_desc.label = "sentence glyph page";
}

LayerGlyphPage::~LayerGlyphPage()
{
	if (m_texture)
		m_device.Release_Texture(m_texture);
}

bool LayerGlyphPage::Resize(std::uint32_t width, std::uint32_t height)
{
	constexpr auto maxBytes = std::numeric_limits<std::uint32_t>::max();
	if (!width || !height || width > maxBytes / expandedBytes || height > maxBytes / (width * expandedBytes) ||
		width > m_device.Caps().maxTextureSize || height > m_device.Caps().maxTextureSize)
		return false;
	if (!m_packed.empty() && m_desc.width == width && m_desc.height == height)
		return true;
	m_packed.assign(std::size_t(width) * height * packedBytes, 0);
	if (m_texture)
		m_device.Release_Texture(m_texture);
	m_texture = {};
	m_desc.width = width;
	m_desc.height = height;
	m_dirty = Render::DirtyRectAccumulator::From_Texture_Source(m_desc, legacyFormat);
	m_dirty.Mark_All();
	return true;
}

bool LayerGlyphPage::Write(const Render::TextureRegion &region, std::span<const std::uint8_t> packed,
	std::uint32_t sourceRowPitch)
{
	if (m_packed.empty() || !region.width || !region.height || region.x >= m_desc.width || region.y >= m_desc.height ||
		region.width > m_desc.width - region.x || region.height > m_desc.height - region.y)
		return false;
	const auto rowBytes = region.width * packedBytes;
	if (sourceRowPitch < rowBytes ||
		std::uint64_t(region.height - 1) * sourceRowPitch + rowBytes > packed.size() || !m_dirty.Mark_Region(region))
		return false;
	const auto destinationPitch = m_desc.width * packedBytes;
	auto *destination = m_packed.data() + std::size_t(region.y) * destinationPitch + region.x * packedBytes;
	for (std::uint32_t row = 0; row < region.height; ++row)
		std::memcpy(destination + std::size_t(row) * destinationPitch, packed.data() + std::size_t(row) * sourceRowPitch, rowBytes);
	return true;
}

bool LayerGlyphPage::Prepare_Before_Overlay(std::string &error)
{
	using namespace Render;
	error.clear();
	if (m_packed.empty())
	{
		error = "Glyph page has no extent";
		return false;
	}
	if (!m_sampler)
	{
		SamplerDesc desc;
		desc.addressU = desc.addressV = AddressMode::Clamp;
		desc.minFilter = desc.magFilter = Filter::Nearest;
		desc.mipFilter = MipFilter::None;
		m_sampler = m_device.Create_Sampler(desc);
	}
	if (!m_texture)
		m_texture = m_device.Create_Texture(m_desc);
	if (!m_sampler || !m_texture)
	{
		error = "Could not allocate the glyph page or nearest sampler";
		return false;
	}
	if (m_dirty.Empty())
		return true;

	const SourceSubresourcePitch pitch{m_desc.width * packedBytes, 0};
	std::vector<DirtyUploadRegion> uploads;
	if (!m_dirty.Build_Upload_Regions(legacyFormat, uploads, &pitch, 1, false, &error))
		return false;
	for (const auto &upload : uploads)
	{
		std::vector<std::uint8_t> expanded(upload.destinationLayout.totalBytes);
		ConvertSubresourceDesc desc;
		desc.sourceFormat = legacyFormat;
		desc.width = upload.region.width;
		desc.height = upload.region.height;
		desc.source = m_packed.data() + upload.sourceByteOffset;
		desc.sourceRowPitch = pitch.rowPitch;
		desc.destination = expanded.data();
		desc.destinationRowPitch = upload.destinationLayout.rowBytes;
		if (!Convert_Subresource(desc))
		{
			error = "Could not expand A4R4G4B4 glyph texels to BGRA8";
			return false;
		}
		m_device.Upload_Texture(m_texture, upload.region, expanded.data(), desc.destinationRowPitch, 0);
	}
	m_dirty.Clear();
	return true;
}

Render::TextureId LayerGlyphPage::Texture() const
{
	return m_dirty.Empty() && m_sampler ? m_texture : Render::TextureId{};
}

}
