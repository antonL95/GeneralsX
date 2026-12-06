#pragma once

#include "RetailWaterReflectionPass.h"
#include "RetailWaterReflectionScene.h"
#include "RetailPcaWaterPass.h"

#include <map>
#include <memory>

class W3DLayerFrame;
class TextureClass;
struct W3DLayerScene;

namespace RetailFX
{

class LiveWater
{
public:
	enum class StandingVariant : unsigned
	{
		Plain = 0,
		Full = 1,
		Pca = 2
	};

	explicit LiveWater(W3DLayerFrame &layer);

	void Begin_Frame(unsigned frame);
	void Finish_Frame();
	void Invalidate_Reflection();
	bool Wants_Reflection() const;
	bool Has_Reflection_Source() const { return static_cast<bool>(m_pendingWorld); }
	void Reflect(const ReflectionCamera &camera, float plane, const std::array<float, 4> &bounds, int size,
		const std::function<bool(const ReflectedSceneView &)> &drawWorld);
	void Prepare_Standing(int polygonId, StandingVariant variant, float plane, const W3DLayerScene &scene, bool additive,
		bool needsReflection, const NativePass::WaterLayerProgram &program,
		const std::function<TextureClass *(std::string_view)> &findTexture);
	void Draw_Standing(int polygonId, std::vector<WaterVertex> &vertices, std::vector<std::uint16_t> &indices,
		const Render::Viewport &viewport, const SetBinding &setBinding);
	void Prepare_River(int polygonId, const W3DLayerScene &scene, bool additive,
		const NativePass::WaterLayerProgram &program, const std::function<TextureClass *(std::string_view)> &findTexture);
	void Draw_River(int polygonId, std::span<const RiverWaterVertex> vertices, std::span<const std::uint16_t> indices,
		const Render::Viewport &viewport, const SetBinding &setBinding);
	void Draw_Reflection_Overlay(std::span<const std::array<float, 3>> positions, std::span<const std::uint16_t> indices,
		const std::array<float, 16> &view, const std::array<float, 16> &projection,
		const std::array<float, 16> &viewToTexture, const std::array<float, 4> &strength);

private:
	struct PreparedSurface
	{
		PcaWaterSurface surface;
		Render::TextureId reflection;
		RetailPcaWaterPass *pass;
	};

	void Ensure_Reflection_Copy();
	void Reset_Passes_If_Formats_Changed(const Render::TargetFormats &formats);

	W3DLayerFrame &m_layer;
	RetailWaterReflectionScene m_world;
	RetailWaterReflectionPass m_copy;
	RetailWaterReflectionOverlay m_overlay;
	WaterReflectionFrame m_reflection;
	Render::TextureId m_pendingWorld;
	std::array<float, 4> m_pendingBounds{};
	int m_pendingSize = 0;
	float m_pendingPlane = 0.0f;
	unsigned m_worldRevision = 0;
	unsigned m_copyRevision = 0;
	Render::TargetFormats m_formats;
	std::array<std::unique_ptr<RetailPcaWaterPass>, 6> m_standingPasses;
	std::array<std::unique_ptr<RetailPcaWaterPass>, 2> m_riverPasses;
	std::map<int, PreparedSurface> m_standingSurfaces;
	std::map<int, PreparedSurface> m_riverSurfaces;
	Render::ReadbackId m_reflectionPicture;
	unsigned m_pictureFrame = 0;
	unsigned m_pictureSize = 0;
	unsigned m_frame = 0;
};

}
