#pragma once

#include "GameClient/ParticleMotion.h"
#include "WW3D2/RenderDevice.h"

namespace Render
{

class LayerParticleMotion
{
public:
	explicit LayerParticleMotion(Device &device) : device(device) {}
	~LayerParticleMotion();

	bool Initialize(std::string &error);
	void Reset();
	bool Update(std::span<const ParticleMotion::Invocation> invocations, std::span<const ParticleMotion::Step> steps);
	bool Read(std::span<ParticleMotion::State> states);
	StorageBinding Binding() const { return {storage, 0, bytes}; }

private:
	bool Reserve(std::uint32_t count);
	Device &device;
	PipelineId pipeline;
	BufferId storage;
	std::uint32_t bytes = 0;
};

}
