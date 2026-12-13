#pragma once

#include "W3DDevice/GameClient/LayerParticleGeometry.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderSortBatches.h"

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Render
{

enum class ParticleBlend : std::uint8_t { Additive, Alpha, AlphaTest, Multiply };
enum class ParticleFacing : std::uint8_t { Billboard, Flat };

struct ParticleBatchDesc
{
	TextureId texture;
	SamplerId sampler;
	ParticleBlend blend;
	ParticleFacing facing;
	bool groundFade = false;
	bool sorted = false;
	float depth = 0.0f;
	ScissorRect screen;
};

struct ParticleBatch : ParticleBatchDesc
{
	std::uint32_t first = 0;
	std::uint32_t count = 0;
};

struct ParticleView
{
	std::array<float, 4> viewRows[3]{};
	std::array<float, 4> projectionRows[4]{};
	std::array<float, 4> cameraRight{};
	std::array<float, 4> cameraUp{};
	std::array<float, 4> boundsCenter{};
	std::array<float, 4> boundsExtent{};
};

float Particle_View_Depth(const ParticleView &view, BillboardGroundClip::Vec3 position);

class LayerParticles
{
public:
	explicit LayerParticles(Device &device);
	~LayerParticles();

	void Prewarm(const TargetFormats &targetFormats);
	void Begin(const ParticleView &view, const TargetFormats &formats, Viewport viewport, ScissorRect scissor);
	bool Set_Height_Samples(std::shared_ptr<const ParticleHeightSamples> samples);
	std::uint32_t Add(std::span<const ParticleRecord> records, const ParticleBatchDesc &desc);
	bool Upload(std::string &error);
	void Set_Motion_Storage(const StorageBinding &binding) { motionStorage = binding; }
	bool Draw(std::uint32_t index, std::string &error);
	const ParticleBatch &Batch(std::uint32_t index) const { return batches[index]; }

private:
	bool Prepare_Resources(std::string &error);
	PipelineId Pipeline(ParticleBlend blend, std::string &error);
	TextureId Upload_Heights(const ParticleHeightTexture &source);

	Device &device;
	ParticleView view;
	TargetFormats formats;
	Viewport viewport;
	ScissorRect scissor;
	std::vector<ParticleRecord> records;
	std::vector<ParticleBatch> batches;
	StorageBinding storage;
	StorageBinding motionStorage;
	TextureId groundTexture;
	TextureId borderTexture;
	TextureId emptyHeight;
	TextureId white;
	SamplerId heightSampler;
	SamplerId imageSampler;
	ShaderId vertex;
	ShaderId pixel;
	std::array<PipelineId, 4> pipelines{};
	std::array<float, 4> heightParams{};
	std::shared_ptr<const ParticleHeightSamples> heightSamples;
};

}
