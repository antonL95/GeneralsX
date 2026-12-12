#include "W3DDevice/GameClient/LayerParticleGeometry.h"

#include <algorithm>
#include <cmath>

namespace Render
{
namespace
{

std::uint32_t Colour_Byte(float value)
{
	return static_cast<std::uint32_t>(std::min(1.0f, std::max(0.0f, value)) * 255.0f);
}

float Legacy_Height_Cell(float gridCoordinate)
{
	constexpr float almostOne = 0x1.fffffep-1f;
	return std::trunc(std::signbit(gridCoordinate) ? gridCoordinate - almostOne : gridCoordinate);
}

ParticleHeightTexture Build_Height_Texture(ParticleHeightSource source)
{
	const std::size_t count = static_cast<std::size_t>(source.width) * source.height;
	if (count == 0 || count > source.samples.size())
		return {};

	const auto samples = source.samples.first(count);
	return {std::vector<float>(samples.begin(), samples.end()), source.width, source.height};
}

}

ParticleRecord Pack_Particle_Record(BillboardGroundClip::Vec3 position, float size, std::uint8_t angle,
	const std::array<float, 4> &colour)
{
	const std::uint32_t argb = (Colour_Byte(colour[3]) << 24) | (Colour_Byte(colour[0]) << 16) |
		(Colour_Byte(colour[1]) << 8) | Colour_Byte(colour[2]);
	return {{position.x, position.y, position.z}, size, static_cast<float>(angle), argb, colour[3], 0.0f};
}

std::uint32_t Ground_Particle_Colour(const ParticleRecord &record, float alphaScale)
{
	return (record.colour & 0x00ffffffu) | (Colour_Byte(record.groundAlpha * alphaScale) << 24);
}

ParticleHeightSamples Build_Particle_Height_Samples(ParticleHeightSource terrain, ParticleHeightSource border,
	std::uint32_t borderSize, float heightScale, float inverseCellSize)
{
	auto heights = ParticleHeightSamples{Build_Height_Texture(terrain), {}, borderSize, heightScale, inverseCellSize};
	if (border.samples.data() != terrain.samples.data() || border.width != terrain.width || border.height != terrain.height)
		heights.border = Build_Height_Texture(border);
	return heights;
}

float ParticleHeightSamples::Height(float x, float y) const
{
	const float gridX = x * inverseCellSize;
	const float gridY = y * inverseCellSize;
	if (terrain.texels.empty() || !std::isfinite(gridX) || !std::isfinite(gridY))
		return 0.0f;

	const float floorX = Legacy_Height_Cell(gridX);
	const float floorY = Legacy_Height_Cell(gridY);
	const float ix = floorX + static_cast<float>(borderSize);
	const float iy = floorY + static_cast<float>(borderSize);
	if (ix < 1.0f || iy < 1.0f || ix > static_cast<float>(terrain.width) - 3.0f ||
		iy > static_cast<float>(terrain.height) - 3.0f)
	{
		const auto &source = border.texels.empty() ? terrain : border;
		const auto clampedX = static_cast<std::size_t>(std::clamp(ix, 0.0f, static_cast<float>(source.width - 1)));
		const auto clampedY = static_cast<std::size_t>(std::clamp(iy, 0.0f, static_cast<float>(source.height - 1)));
		return source.texels[clampedY * source.width + clampedX] * heightScale;
	}

	const float fx = gridX - floorX;
	const float fy = gridY - floorY;
	const auto cell = static_cast<std::size_t>(iy) * terrain.width + static_cast<std::size_t>(ix);
	const float p0 = terrain.texels[cell];
	const float p2 = terrain.texels[cell + terrain.width + 1];
	if (fy > fx)
	{
		const float p3 = terrain.texels[cell + terrain.width];
		return (p3 + (1.0f - fy) * (p0 - p3) + fx * (p2 - p3)) * heightScale;
	}
	const float p1 = terrain.texels[cell + 1];
	return (p1 + fy * (p2 - p1) + (1.0f - fx) * (p0 - p1)) * heightScale;
}

std::array<GroundFan, 2> Build_Ground_Fan_Slots(std::array<BillboardGroundClip::ClipVertex, 4> corners,
	const std::array<float, 4> &groundHeights)
{
	std::array<GroundFan, 2> fans{};
	BillboardGroundClip::visitGroundBands(corners, groundHeights, [&](std::span<const BillboardGroundClip::ClipVertex> band,
		bool rampAlpha, float inverseFade)
	{
		auto &fan = fans[rampAlpha ? 0 : 1];
		const auto vertex = [&](std::size_t index)
		{
			return BillboardGroundClip::applyGroundAlpha(band[index], rampAlpha, inverseFade);
		};
		for (std::size_t i = 1; i + 1 < band.size(); ++i)
		{
			fan.slots[fan.count++] = vertex(0);
			fan.slots[fan.count++] = vertex(i);
			fan.slots[fan.count++] = vertex(i + 1);
		}
	});
	return fans;
}

}
