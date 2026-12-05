#pragma once

#include "RetailWaterReflectionPass.h"
#include "RetailWaterReflectionScene.h"

class W3DLayerFrame;

namespace RetailFX
{

class LiveWater
{
public:
	explicit LiveWater(W3DLayerFrame &layer);

	void Begin_Frame(unsigned frame);
	bool Wants_Reflection() const;
	void Reflect(const ReflectionCamera &camera, float plane, const std::array<float, 4> &bounds, int size,
		const std::function<bool(const ReflectedSceneView &)> &drawWorld);

private:
	W3DLayerFrame &m_layer;
	RetailWaterReflectionScene m_world;
	RetailWaterReflectionPass m_copy;
	WaterReflectionFrame m_reflection;
	unsigned m_frame = 0;
};

}
