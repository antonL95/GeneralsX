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
	explicit LiveWater(W3DLayerFrame &layer);

	void Begin_Frame(unsigned frame);
	void Finish_Frame();
	bool Wants_Reflection() const;
	void Reflect(const ReflectionCamera &camera, float plane, const std::array<float, 4> &bounds, int size,
		const std::function<bool(const ReflectedSceneView &)> &drawWorld);
	void Prepare_Pca(int polygonId, float plane, const W3DLayerScene &scene, bool additive,
		const NativePass::WaterLayerProgram &program, const std::function<TextureClass *(std::string_view)> &findTexture);
	void Draw_Pca(int polygonId, std::vector<WaterVertex> &vertices, std::vector<std::uint16_t> &indices,
		const Render::Viewport &viewport, const SetBinding &setBinding);

private:
	struct PreparedSurface
	{
		PcaWaterSurface surface;
		Render::TextureId reflection;
		RetailPcaWaterPass *pass;
	};

	W3DLayerFrame &m_layer;
	RetailWaterReflectionScene m_world;
	RetailWaterReflectionPass m_copy;
	WaterReflectionFrame m_reflection;
	Render::TargetFormats m_formats;
	std::array<std::unique_ptr<RetailPcaWaterPass>, 2> m_pca;
	std::map<int, PreparedSurface> m_surfaces;
	Render::ReadbackId m_reflectionPicture;
	unsigned m_pictureFrame = 0;
	unsigned m_pictureSize = 0;
	unsigned m_frame = 0;
};

}
