/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// W3DParticleSys.cpp
// W3D Particle System implementation
// Author: Michael S. Booth, November 2001

#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "GameClient/Color.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameClient/TerrainVisual.h"
#include "W3DDevice/GameClient/LayerParticles.h"
#include "W3DDevice/GameClient/LayerParticleMotion.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DRetailGpuParticles.h"
#include "W3DDevice/GameClient/W3DSmudge.h"
#include "W3DDevice/GameClient/W3DSnow.h"
#include "W3DDevice/GameClient/W3DBillboardParticles.h"
#include "W3DDevice/GameClient/W3DTerrainParticles.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/RenderTextureSampler.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

struct ModelParticleEntry
{
	RenderObjClass *model = nullptr;
	Vector3 position{0.0f, 0.0f, 0.0f};
	Real margin = 0.0f;
	Matrix3D transform{true};
	std::string templateName;
	Int systemID = 0;
	Real angle = 0.0f;
	bool hasTarget = false;
};

struct GpuSpawnTuple
{
	Coord3D position{};
	Coord3D velocity{};
	UnsignedInt lifetime = 0;
	UnsignedInt createTimestamp = 0;
	Real seed = 0.0f;
};

struct GpuFallbackTuple
{
	Vector3 pos{0.0f, 0.0f, 0.0f};
	Real size = 0.0f;
	Vector4 rgba{1.0f, 1.0f, 1.0f, 1.0f};
	uint8 angleByte = 0;
	uint8 frameByte = 0;
};

struct GpuParticleSystemSnapshot
{
	RefCountPtr<TextureClass> texture;
	AsciiString templateName;
	ParticleSystemInfo::ParticleShaderType shaderType = ParticleSystemInfo::INVALID_SHADER;
	bool canDrawGpu = false;
	ParticleSystemTemplate::GpuDrawSettings settings{};
	UnsignedInt gpuFramesPerRow = 0;
	std::vector<GpuSpawnTuple> spawns;
	std::vector<GpuFallbackTuple> fallback;
};

struct CpuParticleTuple
{
	Vector3 pos{0.0f, 0.0f, 0.0f};
	Real size = 0.0f;
	Vector4 rgba{1.0f, 1.0f, 1.0f, 1.0f};
	uint8 angleByte = 0;
	unsigned int personality = 0;
	Smudge *smudge = nullptr;
};

struct CpuParticleSystemSnapshot
{
	RefCountPtr<TextureClass> texture;
	ParticleSystemInfo::ParticleShaderType shaderType = ParticleSystemInfo::INVALID_SHADER;
	ParticleSystemInfo::ParticleAlignmentType alignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
	ParticlePriorityType priority = AREA_EFFECT;
	UnsignedInt volumeParticleDepth = 0;
	Int systemID = 0;
	Bool usingParticles = FALSE;
	Bool usingStreak = FALSE;
	Bool usingVolumeParticles = FALSE;
	Bool usingSmudge = FALSE;
	Bool directedStreak = FALSE;
	Bool fieldParticle = FALSE;
	bool gpuMotion = false;
	std::vector<CpuParticleTuple> particles;
	std::uint32_t firstSprite = 0;
	std::uint32_t spriteCount = 0;
	Vector3 spriteMin;
	Vector3 spriteMax;
	Vector3 depthMin;
	Vector3 depthMax;
	float minSpriteSize = 0.0f;
	float maxSpriteSize = 0.0f;
};

struct ParticleRenderSnapshot
{
	UnsignedInt clientFrame = 0;
	std::vector<ModelParticleEntry> models;
	std::vector<GpuParticleSystemSnapshot> gpuSystems;
	std::vector<CpuParticleSystemSnapshot> cpuSystems;
	std::vector<Render::ParticleRecord> sprites;
	RefCountPtr<WorldHeightMap> groundMap;
	RefCountPtr<WorldHeightMap> borderMap;
	std::uint64_t groundRevision = 0;
	std::uint64_t borderRevision = 0;
	std::shared_ptr<const Render::ParticleHeightSamples> heightSamples;

	~ParticleRenderSnapshot()
	{
		clear();
	}

	void clear()
	{
		for (auto &entry : models)
		{
			if (entry.model)
				entry.model->Release_Ref();
		}
		models.clear();
		gpuSystems.clear();
		cpuSystems.clear();
		sprites.clear();
		clientFrame = 0;
	}
};

namespace
{
Render::ParticleHeightSource heightSource(const WorldHeightMap &map)
{
	return {std::span<const std::uint16_t>(map.getDataPtr(), map.getDataSize()),
		static_cast<std::uint32_t>(map.getXExtent()), static_cast<std::uint32_t>(map.getYExtent())};
}

void prepareParticleHeights(ParticleRenderSnapshot &snapshot)
{
	auto *border = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
	auto *ground = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : border;
	if (!ground || !border)
	{
		snapshot.heightSamples.reset();
		snapshot.groundMap.Clear();
		snapshot.borderMap.Clear();
		return;
	}
	if (snapshot.groundMap.Peek() == ground && snapshot.borderMap.Peek() == border &&
		snapshot.groundRevision == ground->getHeightRevision() && snapshot.borderRevision == border->getHeightRevision())
		return;
	snapshot.groundMap = ground;
	snapshot.borderMap = border;
	snapshot.groundRevision = ground->getHeightRevision();
	snapshot.borderRevision = border->getHeightRevision();
	snapshot.heightSamples = std::make_shared<Render::ParticleHeightSamples>(Render::Build_Particle_Height_Samples(
		heightSource(*ground), heightSource(*border), ground->getBorderSizeInline(), ground->getHeightScale(),
		1.0f / MAP_XY_FACTOR));
}

bool usesSpriteInstances(const CpuParticleSystemSnapshot &system)
{
	return system.usingParticles && (system.alignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD ||
		system.alignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_XYPLANAR) &&
		system.shaderType >= ParticleSystemInfo::ADDITIVE && system.shaderType <= ParticleSystemInfo::MULTIPLY;
}

const ShaderClass *spritePreset(ParticleSystemInfo::ParticleShaderType blend)
{
	switch (blend)
	{
	case ParticleSystemInfo::ADDITIVE: return &ShaderClass::_PresetAdditiveSpriteShader;
	case ParticleSystemInfo::ALPHA: return &ShaderClass::_PresetAlphaSpriteShader;
	case ParticleSystemInfo::ALPHA_TEST: return &ShaderClass::_PresetATestSpriteShader;
	case ParticleSystemInfo::MULTIPLY: return &ShaderClass::_PresetMultiplicativeSpriteShader;
	case ParticleSystemInfo::INVALID_SHADER:
	case ParticleSystemInfo::PARTICLE_SHADER_TYPE_COUNT:
		return nullptr;
	}
	return nullptr;
}

void addSprite(ParticleRenderSnapshot &snapshot, CpuParticleSystemSnapshot &system, const ParticleSystem &source,
	Particle &particle)
{
	const auto &colour = *particle.getColor();
	const float size = particle.getSize();
	const auto angle = static_cast<std::uint8_t>(particle.getAngle() * 255.0f / (2.0f * PI));
	const auto slot = particle.motionSlot();
	const auto position = slot == ParticleMotion::noSlot ? *particle.getPosition() : Coord3D{};
	auto record = Render::Pack_Particle_Record({position.x, position.y, position.z}, size, angle,
		{colour.red, colour.green, colour.blue, particle.getAlpha()});
	Vector3 center(position.x, position.y, position.z);
	float margin = 0.0f;
	if (slot != ParticleMotion::noSlot)
	{
		record.motionSlot = slot + 1;
		const auto estimate = source.estimateMotion(particle);
		center.Set(estimate.position[0], estimate.position[1], estimate.position[2]);
		margin = estimate.margin;
	}
	snapshot.sprites.push_back(record);
	const Vector3 reach(margin, margin, margin);
	if (system.spriteCount++ == 0)
	{
		system.spriteMin = center - reach;
		system.spriteMax = center + reach;
		system.depthMin = system.depthMax = center;
		system.minSpriteSize = system.maxSpriteSize = size;
	}
	else
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			system.spriteMin[axis] = std::min(system.spriteMin[axis], center[axis] - margin);
			system.spriteMax[axis] = std::max(system.spriteMax[axis], center[axis] + margin);
			system.depthMin[axis] = std::min(system.depthMin[axis], center[axis]);
			system.depthMax[axis] = std::max(system.depthMax[axis], center[axis]);
		}
		system.minSpriteSize = std::min(system.minSpriteSize, size);
		system.maxSpriteSize = std::max(system.maxSpriteSize, size);
	}
}

Render::ParticleView makeParticleView(CameraClass &camera, const AABoxClass &bounds)
{
	Matrix3D view;
	camera.Get_View_Matrix(&view);
	Matrix4x4 projection;
	camera.Get_D3D_Projection_Matrix(&projection);
	Render::ParticleView result;
	for (int row = 0; row < 3; ++row)
		result.viewRows[row] = {view[row].X, view[row].Y, view[row].Z, view[row].W};
	for (int row = 0; row < 4; ++row)
		result.projectionRows[row] = {projection[row].X, projection[row].Y, projection[row].Z, projection[row].W};
	const auto right = camera.Get_Transform().Get_X_Vector();
	const auto up = camera.Get_Transform().Get_Y_Vector();
	result.cameraRight = {right.X, right.Y, right.Z};
	result.cameraUp = {up.X, up.Y, up.Z};
	result.boundsCenter = {bounds.Center.X, bounds.Center.Y, bounds.Center.Z};
	result.boundsExtent = {bounds.Extent.X, bounds.Extent.Y, bounds.Extent.Z};
	return result;
}

Render::ScissorRect spriteScreenBounds(const CpuParticleSystemSnapshot &system, const Render::ParticleView &view,
	const Render::Viewport &viewport, const Render::ScissorRect &scissor, bool flat)
{
	constexpr float squareDiagonal = 1.4142135623730950488f;
	const float radius = std::max(std::abs(system.minSpriteSize), std::abs(system.maxSpriteSize)) *
		(flat ? squareDiagonal : squareDiagonal * 0.5f);
	float left = std::numeric_limits<float>::max(), right = -left, top = left, bottom = right;
	for (unsigned corner = 0; corner < 8; ++corner)
	{
		std::array<float, 4> p{0.0f, 0.0f, 0.0f, 1.0f};
		for (unsigned axis = 0; axis < 3; ++axis)
			p[axis] = corner & (1u << axis) ? system.spriteMax[axis] + radius : system.spriteMin[axis] - radius;
		const auto dot = [](const std::array<float, 4> &a, const std::array<float, 4> &b) {
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
		};
		const std::array<float, 4> camera{dot(view.viewRows[0], p), dot(view.viewRows[1], p),
			dot(view.viewRows[2], p), 1.0f};
		const float w = dot(view.projectionRows[3], camera);
		if (!(w > 0) || dot(view.projectionRows[2], camera) <= 0)
			return scissor;
		const float x = dot(view.projectionRows[0], camera) / w;
		const float y = dot(view.projectionRows[1], camera) / w;
		if (!std::isfinite(x) || !std::isfinite(y))
			return scissor;
		left = std::min(left, viewport.x + (x * 0.5f + 0.5f) * viewport.width);
		right = std::max(right, viewport.x + (x * 0.5f + 0.5f) * viewport.width);
		top = std::min(top, viewport.y + (0.5f - y * 0.5f) * viewport.height);
		bottom = std::max(bottom, viewport.y + (0.5f - y * 0.5f) * viewport.height);
	}
	const float minX = static_cast<float>(scissor.x);
	const float minY = static_cast<float>(scissor.y);
	const float maxX = minX + static_cast<float>(scissor.width);
	const float maxY = minY + static_cast<float>(scissor.height);
	const auto x = static_cast<std::int32_t>(std::clamp(std::floor(left) - 1.0f, minX, maxX));
	const auto y = static_cast<std::int32_t>(std::clamp(std::floor(top) - 1.0f, minY, maxY));
	const auto endX = static_cast<std::int32_t>(std::clamp(std::ceil(right) + 1.0f, minX, maxX));
	const auto endY = static_cast<std::int32_t>(std::clamp(std::ceil(bottom) + 1.0f, minY, maxY));
	return {x, y, static_cast<std::uint32_t>(endX - x), static_cast<std::uint32_t>(endY - y)};
}

std::uint32_t visibleFieldSprites(const CpuParticleSystemSnapshot &system, std::span<const Render::ParticleRecord> sprites,
	const AABoxClass &bounds)
{
	bool inside = true;
	for (int axis = 0; axis < 3; ++axis)
	{
		const float center = bounds.Center[axis];
		const float extent = bounds.Extent[axis];
		if (system.spriteMin[axis] - center > extent + system.maxSpriteSize ||
			center - system.spriteMax[axis] > extent + system.maxSpriteSize)
			return 0;
		const float farthest = std::max(std::abs(system.spriteMin[axis] - center), std::abs(system.spriteMax[axis] - center));
		inside &= farthest <= extent + system.minSpriteSize;
	}
	if (inside)
		return static_cast<std::uint32_t>(sprites.size());
	return static_cast<std::uint32_t>(std::count_if(sprites.begin(), sprites.end(), [&](const Render::ParticleRecord &sprite) {
		return std::abs(sprite.position[0] - bounds.Center.X) <= bounds.Extent.X + sprite.size &&
			std::abs(sprite.position[1] - bounds.Center.Y) <= bounds.Extent.Y + sprite.size &&
			std::abs(sprite.position[2] - bounds.Center.Z) <= bounds.Extent.Z + sprite.size;
	}));
}

void drawSpriteBatch(void *context, std::uint32_t batch)
{
	auto &particles = *static_cast<Render::LayerParticles *>(context);
	std::string error;
	if (!particles.Draw(batch, error))
		std::fprintf(stderr, "Particle instance draw failed: %s\n", error.c_str());
}

bool prepareSpriteBatches(W3DLayerFrame &frame, Render::LayerParticles &particles, CameraClass &camera,
	const ParticleRenderSnapshot &snapshot, const AABoxClass &bounds)
{
	const auto *scene = frame.Active_Scene();
	if (!scene)
		return false;
	const auto &cameraViewport = camera.Get_Viewport();
	W3DLayerTerrainViewportInput viewportInput;
	viewportInput.minX = cameraViewport.Min.X;
	viewportInput.minY = cameraViewport.Min.Y;
	viewportInput.maxX = cameraViewport.Max.X;
	viewportInput.maxY = cameraViewport.Max.Y;
	viewportInput.targetWidth = scene->width;
	viewportInput.targetHeight = scene->height;
	camera.Get_Depth_Range(&viewportInput.minDepth, &viewportInput.maxDepth);
	Render::Viewport viewport;
	Render::ScissorRect scissor;
	if (!Compute_Terrain_Viewport(viewportInput, viewport, scissor))
		return false;

	const auto view = makeParticleView(camera, bounds);
	particles.Begin(view, scene->formats, viewport, scissor);
	if (const auto *motion = frame.Particle_Motion())
		particles.Set_Motion_Storage(motion->Binding());
	if (!particles.Set_Height_Samples(snapshot.heightSamples))
	{
		std::fprintf(stderr, "Particle height texture allocation failed\n");
		return false;
	}

	const auto samplerPolicy = Render::Make_Sampler_Filter_Policy(
		static_cast<TextureFilterClass::TextureFilterMode>(WW3D::Get_Texture_Filter()), WW3D::Get_Anisotropy_Level(),
		frame.Device().Caps());
	for (const auto &system : snapshot.cpuSystems)
	{
		if (!system.spriteCount)
			continue;
		Render::ParticleBatchDesc desc{};
		desc.blend = static_cast<Render::ParticleBlend>(system.shaderType - ParticleSystemInfo::ADDITIVE);
		const bool flat = system.alignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_XYPLANAR;
		desc.facing = flat ? Render::ParticleFacing::Flat : Render::ParticleFacing::Billboard;
		desc.groundFade = !flat && desc.blend == Render::ParticleBlend::Alpha && snapshot.heightSamples;
		desc.sorted = !flat && desc.blend != Render::ParticleBlend::AlphaTest && WW3D::Is_Sorting_Enabled();
		if (auto *texture = system.texture.Peek())
		{
			desc.texture = frame.Textures().Bind(texture->Peek_D3D_Base_Texture());
			Render::SamplerDesc sampler;
			if (Render::Map_Texture_Filter(texture->Get_Filter(), samplerPolicy, 0, sampler))
				desc.sampler = frame.Device().Create_Sampler(sampler);
		}
		if (desc.sorted)
		{
			const Vector3 center = (system.depthMin + system.depthMax) * 0.5f;
			desc.depth = Render::Particle_View_Depth(view, {center.X, center.Y, center.Z});
			desc.screen = spriteScreenBounds(system, view, viewport, scissor, flat);
		}
		particles.Add(std::span<const Render::ParticleRecord>(snapshot.sprites).subspan(system.firstSprite, system.spriteCount),
			desc);
	}

	std::string error;
	if (particles.Upload(error))
		return true;
	std::fprintf(stderr, "Particle instance upload failed: %s\n", error.c_str());
	return false;
}

void setModelParticleAppearance(RenderObjClass& model, Real opacity, unsigned tint, bool additive)
{
	const int subCount = model.Get_Num_Sub_Objects();
	if (subCount == 0)
	{
		model.Set_Sub_Object_Opacity(opacity);
		model.Set_Particle_Tint(tint, additive);
		return;
	}
	for (int i = 0; i < subCount; ++i)
	{
		auto* child = model.Get_Sub_Object(i);
		if (child)
		{
			setModelParticleAppearance(*child, opacity, tint, additive);
			child->Release_Ref();
		}
	}
}

std::string particleModelName(const ParticleSystem& system)
{
	std::string name(system.getParticleTypeName().str());
	if (name.size() > 4 && stricmp(name.c_str() + name.size() - 4, ".w3d") == 0)
		name.resize(name.size() - 4);
	return name;
}

void renderModelParticles(RenderInfoClass& info, const ParticleRenderSnapshot& snapshot, const AABoxClass& bounds)
{
	if (snapshot.models.empty())
		return;
	const bool traceTargetMatrices = std::getenv("GENERALSX_TEST_PARTICLE_MODEL") != nullptr;
	const bool traceOrientation = std::getenv("GENERALSX_TEST_PARTICLE_ORIENTATION") != nullptr;
	bool anyDrawn = false;
	for (const auto& entry : snapshot.models)
	{
		if (!entry.model)
			continue;
		if (WWMath::Fabs(entry.position.X - bounds.Center.X) > bounds.Extent.X + entry.margin ||
			WWMath::Fabs(entry.position.Y - bounds.Center.Y) > bounds.Extent.Y + entry.margin ||
			WWMath::Fabs(entry.position.Z - bounds.Center.Z) > bounds.Extent.Z + entry.margin)
			continue;
		if (traceOrientation && !entry.templateName.empty())
			std::fprintf(stderr, "TEST particle-orientation frame=%u name=%s angle=%.5f x-axis=%.5f,%.5f,%.5f\n",
				snapshot.clientFrame, entry.templateName.c_str(), entry.angle, entry.transform[0][0], entry.transform[1][0], entry.transform[2][0]);
		if (entry.hasTarget && traceTargetMatrices && !entry.templateName.empty())
			std::fprintf(stderr, "TEST particle-model %u %s id=%d y-axis=%.5f,%.5f,%.5f\n",
				snapshot.clientFrame, entry.templateName.c_str(), entry.systemID, entry.transform[0][1], entry.transform[1][1], entry.transform[2][1]);
		entry.model->Set_Transform(entry.transform);
		entry.model->Render(info);
		anyDrawn = true;
	}
	if (anyDrawn)
		TheDX8MeshRenderer.Flush();
}
}


//------------------------------------------------------------------------------ Performance Timers
//#include "Common/PerfMetrics.h"
//#include "Common/PerfTimer.h"

//-------------------------------------------------------------------------------------------------


W3DParticleSystemManager::W3DParticleSystemManager()
{
	m_batchParticleAlignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
	m_batchShaderType = ParticleSystemInfo::INVALID_SHADER;

	m_pointGroup = nullptr;
	m_streakLine = nullptr;
	m_billboardParticles = nullptr;
	m_terrainParticles = nullptr;
	m_posBuffer = nullptr;
	m_RGBABuffer = nullptr;
	m_sizeBuffer = nullptr;
	m_angleBuffer = nullptr;
	m_readyToRender = false;

	m_onScreenParticleCount = 0;

	m_pointGroup = NEW PointGroupClass();
	//m_streakLine = nullptr;
	m_streakLine = NEW StreakLineClass();
	m_billboardParticles = NEW W3DBillboardParticles();
	m_terrainParticles = NEW W3DTerrainParticles();

	m_posBuffer = NEW_REF( ShareBufferClass<Vector3>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_posBuffer") );
	m_RGBABuffer = NEW_REF( ShareBufferClass<Vector4>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_RGBABuffer") );
	m_sizeBuffer = NEW_REF( ShareBufferClass<float>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_sizeBuffer") );
	m_angleBuffer = NEW_REF( ShareBufferClass<uint8>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_angleBuffer") );
}

W3DParticleSystemManager::~W3DParticleSystemManager()
{
	m_renderSnapshot.reset();
	delete m_pointGroup;

//	W3DDisplay::m_3DScene->Remove_Render_Object( m_streakLine );

	if (m_streakLine)
	{
		REF_PTR_RELEASE(m_streakLine);
	}

	delete m_billboardParticles;
	m_billboardParticles = nullptr;

	delete m_terrainParticles;
	m_terrainParticles = nullptr;

	REF_PTR_RELEASE(m_posBuffer);
	REF_PTR_RELEASE(m_RGBABuffer);
	REF_PTR_RELEASE(m_sizeBuffer);
	REF_PTR_RELEASE(m_angleBuffer);
}

/**
 * Hack because DoParticles is called from Flush(), which is called
 * multiple times per frame.  We only want to render once.
 * @todo Clean up the flag/Flush hack.
 */
void W3DParticleSystemManager::queueParticleRender()
{
	m_readyToRender = true;
}

void W3DParticleSystemManager::loadGpuParticlePass(void *device)
{
	if (device == m_gpuEffectDevice)
		return;
	m_gpuEffectDevice = device;
	m_gpuParticlePass.reset();
	if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/gpuparticle.fxo"))
		m_gpuParticlePass = RetailFX::GpuParticlePass::make(device, *effect, DX8Wrapper::Create_Effect_Shader9);
}

void W3DParticleSystemManager::reset()
{
	ParticleSystemManager::reset();
	m_renderSnapshot.reset();
	m_preparedModels.clear();
	m_preparedTextures.clear();
	m_motionApplied.clear();
	m_motionNext.clear();
	m_motionGenerations.clear();
	m_motionInvocations.clear();
	m_motionSteps.clear();
	m_motionLiveSlots = 0;
	m_motionPrepared = false;
	m_motionEmitters.clear();
	m_motionCompared = 0;
}

void W3DParticleSystemManager::setMotionLayer(W3DLayerFrame *layer)
{
	if (layer == m_motionLayer)
		return;
	m_motionLayer = layer;
	m_motionAvailable = false;
	m_motionApplied.clear();
	m_motionGenerations.clear();
	m_motionPrepared = false;
	if (!layer || !layer->Uses_Native_World() || !layer->Particle_Motion())
		return;
	std::string error;
	m_motionAvailable = layer->Particle_Motion()->Initialize(error);
	if (!m_motionAvailable)
		std::fprintf(stderr, "Particle compute unavailable: %s\n", error.c_str());
}

void W3DParticleSystemManager::prepareMotion()
{
	m_motionInvocations.clear();
	m_motionSteps.clear();
	m_motionNext.clear();
	m_motionLiveSlots = 0;
	m_motionPrepared = m_motionAvailable;
	std::array<std::uint32_t, static_cast<std::size_t>(ParticleMotion::Refusal::Count)> counts{};
	for (auto *system : m_allParticleSystemList)
	{
		if (!system)
			continue;
		counts[static_cast<std::size_t>(system->motionRefusal())] += system->getParticleCount();
		if (!m_motionAvailable || !system->usesGpuMotion())
			continue;
		const auto id = system->getSystemID();
		const auto previous = m_motionApplied.find(id);
		if (previous != m_motionApplied.end())
			system->discardMotionSteps(previous->second);
		const auto steps = system->motionSteps();
		const auto first = system->motionFirst();
		const auto cursor = system->motionCursor();
		const auto begin = static_cast<std::uint32_t>(m_motionSteps.size());
		m_motionSteps.insert(m_motionSteps.end(), steps.begin(), steps.end());
		for (auto *particle = system->getFirstParticle(); particle; particle = particle->m_systemNext)
		{
			const auto slot = particle->motionSlot();
			if (slot == ParticleMotion::noSlot)
				continue;
			m_motionLiveSlots = std::max(m_motionLiveSlots, slot + 1);
			const auto &seed = particle->motionSeed();
			const bool initialize = slot >= m_motionGenerations.size() || m_motionGenerations[slot] != seed.identity[0];
			const auto start = std::max(first, particle->motionBirth());
			if (initialize || start < cursor)
				m_motionInvocations.push_back({{slot, begin + static_cast<std::uint32_t>(start - first),
					static_cast<std::uint32_t>(cursor - start), initialize ? 1u : 0u}, seed});
		}
		m_motionNext.emplace(id, cursor);
	}
	static const bool trace = std::getenv("GENERALSX_TEST_PARTICLE_MOTION") != nullptr;
	if (trace)
		std::fprintf(stderr, "TEST particle-motion frame=%u gpu=%u backend=%u attachment=%u reader=%u draw=%u field=%u\n",
			getClientFrame(), counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
}

bool W3DParticleSystemManager::dispatchMotion()
{
	if (!m_motionPrepared)
		return true;
	auto &motion = *m_motionLayer->Particle_Motion();
	if (!motion.Update(m_motionInvocations, m_motionSteps))
	{
		std::fprintf(stderr, "Particle motion dispatch failed\n");
		return false;
	}
	if (m_motionGenerations.size() < m_motionLiveSlots)
		m_motionGenerations.resize(m_motionLiveSlots);
	for (const auto &invocation : m_motionInvocations)
		m_motionGenerations[invocation.range[0]] = invocation.seed.identity[0];
	m_motionApplied.swap(m_motionNext);
	m_motionPrepared = false;
	return true;
}

void W3DParticleSystemManager::compareShadowMotion()
{
	static const bool shadow = std::getenv("GENERALSX_TEST_PARTICLE_MOTION_SHADOW") != nullptr;
	if (!shadow || !m_motionAvailable || m_motionLayer->Frame_Open() || getClientFrame() == m_motionCompared)
		return;
	m_motionCompared = getClientFrame();
	std::vector<ParticleMotion::State> states(m_nextMotionSlot);
	if (!captureMotion(states))
	{
		std::fprintf(stderr, "TEST particle-shadow capture failed\n");
		return;
	}
	for (auto *system : m_allParticleSystemList)
	{
		if (!system || !system->usesGpuMotion() || !system->getFirstParticle())
			continue;
		const Coord3D *emitter = nullptr;
		if (const auto *object = TheGameLogic->findObjectByID(system->getAttachedObject()))
			emitter = object->getPosition();
		else if (const auto *drawable = TheGameClient->findDrawableByID(system->getAttachedDrawable()))
			emitter = drawable->getPosition();
		float emitterTravel = 0.0f;
		if (emitter)
		{
			const auto first = m_motionEmitters.try_emplace(system->getSystemID(), *emitter).first->second;
			emitterTravel = std::hypot(emitter->x - first.x, emitter->y - first.y, emitter->z - first.z);
		}
		unsigned particles = 0;
		unsigned oldest = 0;
		float error = 0.0f;
		float path = 0.0f;
		unsigned outside = 0;
		constexpr float huge = std::numeric_limits<float>::max();
		Vector3 trueMin(huge, huge, huge), trueMax(-huge, -huge, -huge), sortMin = trueMin, sortMax = trueMax;
		for (auto *particle = system->getFirstParticle(); particle; particle = particle->m_systemNext)
		{
			const auto &gpu = states[particle->motionSlot()].positionSize;
			const auto &cpu = *particle->getPosition();
			const auto &seed = particle->motionSeed().positionSize;
			error = std::max(error, std::hypot(gpu[0] - cpu.x, gpu[1] - cpu.y, gpu[2] - cpu.z));
			path = std::max(path, std::hypot(cpu.x - seed[0], cpu.y - seed[1], cpu.z - seed[2]));
			oldest = std::max(oldest, particle->getElapsedFrames());
			const auto estimate = system->estimateMotion(*particle);
			const float position[] = {cpu.x, cpu.y, cpu.z};
			bool held = true;
			for (int axis = 0; axis < 3; ++axis)
			{
				held &= std::abs(position[axis] - estimate.position[axis]) <= estimate.margin + 0.01f;
				trueMin[axis] = std::min(trueMin[axis], position[axis]);
				trueMax[axis] = std::max(trueMax[axis], position[axis]);
				sortMin[axis] = std::min(sortMin[axis], estimate.position[axis]);
				sortMax[axis] = std::max(sortMax[axis], estimate.position[axis]);
			}
			outside += !held;
			++particles;
		}
		std::fprintf(stderr, "TEST particle-shadow frame=%u system=%u template=%s attached=%d emitterTravel=%f particles=%u "
			"oldest=%u error=%f path=%f center=%f outside=%u\n", getClientFrame(), static_cast<unsigned>(system->getSystemID()),
			system->getTemplate()->getName().str(), emitter != nullptr, emitterTravel, particles, oldest, error, path,
			((trueMin + trueMax - sortMin - sortMax) * 0.5f).Length(), outside);
	}
}

bool W3DParticleSystemManager::captureMotion(std::span<ParticleMotion::State> states)
{
	if (!m_motionAvailable || m_motionLayer->Frame_Open())
		return false;
	prepareMotion();
	auto &device = m_motionLayer->Device();
	device.Begin_Frame();
	const bool dispatched = dispatchMotion();
	device.End_Frame();
	return dispatched && m_motionLiveSlots <= states.size() &&
		m_motionLayer->Particle_Motion()->Read(states.first(m_motionLiveSlots));
}

void W3DParticleSystemManager::prepareDraw()
{
	RT_ACCESS_READ("Particles.list");
	RT_ACCESS_WRITE("Particles.snapshot");
	compareShadowMotion();
	prepareMotion();
	if (!m_renderSnapshot)
		m_renderSnapshot = std::make_unique<ParticleRenderSnapshot>();
	m_renderSnapshot->clear();
	m_renderSnapshot->clientFrame = TheGameClient ? getClientFrame() : 0u;

	if (auto *device = DX8Wrapper::Get_Effect_Device9())
		loadGpuParticlePass(device);
	if (!W3DDisplay::m_assetManager)
		return;

	using MaterialMode = ParticleSystemTemplate::ModelMaterialMode;
	const bool drawSmudge = TheSmudgeManager && TheSmudgeManager->getHardwareSupport() && TheGlobalData->m_useHeatEffects;
	bool groundFadedSprites = false;

	for (ParticleSystem *system : getAllParticleSystems())
	{
		if (!system || !system->getFirstParticle())
			continue;

		const auto *definition = system->getTemplate();
		const bool usesGpu = !system->isUsingSmudge() && definition && definition->usesGpuDraw();
		const bool usesModel = system->isUsingDrawables() && !usesGpu;

		if (!system->getParticleTypeName().isEmpty() && !system->isUsingSmudge())
		{
			bool shouldPrewarm = !usesModel;
			if (usesModel)
			{
				for (Particle *particle = system->getFirstParticle(); particle && !shouldPrewarm; particle = particle->m_systemNext)
				{
					const auto &size = particle->getModelSize();
					shouldPrewarm = size.x > 0.0f && size.y > 0.0f && size.z > 0.0f;
				}
			}
			if (shouldPrewarm)
			{
				const std::string name = usesModel ? particleModelName(*system) : system->getParticleTypeName().str();
				if ((usesModel ? m_preparedModels : m_preparedTextures).insert(name).second)
				{
					if (usesModel)
					{
						RenderObjClass *model = W3DDisplay::m_assetManager->Create_Render_Obj(name.c_str(), 1.0f, 0);
						REF_PTR_RELEASE(model);
					}
					else
					{
						RefCountPtr<TextureClass> texture;
						texture.Assign_No_Add_Ref(W3DDisplay::m_assetManager->Get_Texture(name.c_str()));
						RetailFX::nativeTexture(texture.Peek());
					}
				}
			}
		}

		if (usesModel)
		{
			if (system->getParticleTypeName().isEmpty())
				continue;
			const auto materialMode = definition ? definition->getModelMaterialMode() : MaterialMode::Authored;
			const bool overridesMaterial = materialMode != MaterialMode::Authored;
			const std::string modelName = particleModelName(*system);
			const Matrix3D *target = system->getRetailTargetMatrix();
			const Matrix3D *local = system->getNonIdentityLocalTransform();
			const Int rotation = definition ? definition->getFXRotation() : ParticleSystemTemplate::ROTATION_Z;
			for (Particle *particle = system->getFirstParticle(); particle; particle = particle->m_systemNext)
			{
				const auto &size = particle->getModelSize();
				const Real opacity = particle->getAlpha();
				if (!(size.x > 0.0f && size.y > 0.0f && size.z > 0.0f) || (overridesMaterial && !(opacity > 0.0f)))
					continue;
				auto *model = W3DDisplay::m_assetManager->Create_Render_Obj(modelName.c_str(), 1.0f, 0);
				if (!model)
					break;
				Matrix3D transform(true);
				if (local)
					transform = *local;
				const Real angle = -particle->getAngle();
				if (rotation == ParticleSystemTemplate::ROTATION_X)
					transform.Rotate_X(angle);
				else if (rotation == ParticleSystemTemplate::ROTATION_Y)
					transform.Rotate_Y(angle);
				else if (rotation == ParticleSystemTemplate::ROTATION_Z)
					transform.Rotate_Z(angle);
				else if (rotation == ParticleSystemTemplate::ROTATION_VIEW)
				{
					const Vector3 axis(particle->m_vel.x, -particle->m_vel.y, particle->m_vel.z);
					const Real length2 = axis.Length2();
					if (length2 > 0.0f)
					{
						const Matrix3D base(transform);
						Matrix3D::Multiply(base, Matrix3D(axis / WWMath::Sqrt(length2), angle), &transform);
					}
				}
				const auto *position = particle->getPosition();
				transform.Scale(size.x, size.y, size.z);
				transform.Set_Translation(Vector3(position->x, position->y, position->z));
				if (overridesMaterial)
				{
					unsigned tint = 0xFFFFFFFF;
					if (materialMode != MaterialMode::Opacity)
					{
						const auto *color = particle->getColor();
						const auto channel = [](Real value) { return static_cast<unsigned>(std::clamp(value, 0.0f, 1.0f) * 255.0f); };
						tint = 0xFF000000 | channel(color->red) << 16 | channel(color->green) << 8 | channel(color->blue);
					}
					setModelParticleAppearance(*model, opacity, tint, materialMode == MaterialMode::Emissive);
				}
				ModelParticleEntry entry;
				entry.model = model;
				entry.position.Set(position->x, position->y, position->z);
				entry.margin = std::max({size.x, size.y, size.z}) * 50.0f;
				entry.transform = transform;
				if (definition)
					entry.templateName = definition->getName().str();
				entry.systemID = system->getSystemID();
				entry.angle = particle->getAngle();
				entry.hasTarget = target != nullptr;
				m_renderSnapshot->models.push_back(std::move(entry));
			}
			continue;
		}

		if (usesGpu)
		{
			if (!definition->canDrawGpuParticles())
				continue;
			GpuParticleSystemSnapshot gpu;
			gpu.texture.Assign_No_Add_Ref(W3DDisplay::m_assetManager->Get_Texture(system->getParticleTypeName().str()));
			gpu.templateName = definition->getName();
			gpu.shaderType = system->getShaderType();
			gpu.canDrawGpu = true;
			gpu.settings = definition->getGpuDrawSettings(*system->getFirstParticle(),
				system->getSizeMultiplier() * TheGlobalData->m_particleScale);
			gpu.gpuFramesPerRow = definition->getGpuFramesPerRow();
			const double speed = static_cast<double>(definition->getGpuSpeedMultiplier());
			const double frames = static_cast<double>(definition->getGpuTotalFrames());
			const bool hasAlphaKeys = definition->hasGpuAlphaKeys();
			for (Particle *particle = system->getFirstParticle(); particle; particle = particle->m_systemNext)
			{
				if (!particle->m_lifetime)
					continue;
				gpu.spawns.push_back({
					particle->getGpuSpawnPosition(),
					particle->getGpuSpawnVelocity(),
					particle->m_lifetime,
					particle->getCreateTimestamp(),
					particle->getGpuSeed()
				});
				const auto &pos = *particle->getPosition();
				const Real size = particle->getSize();
				if (size > 0.0f)
				{
					const auto &color = *particle->getColor();
					const Real alpha = hasAlphaKeys ? particle->getAlpha() : 1.0f;
					const Real angle = std::isfinite(particle->getAngle()) ? std::fmod(particle->getAngle(), TWO_PI) : 0.0f;
					const uint8 angleByte = static_cast<uint8>(static_cast<Int>(angle * 256.0f / TWO_PI));
					const double age = static_cast<double>(particle->getElapsedFrames());
					const uint8 frameByte = frames > 0.0 ? static_cast<uint8>(std::fmod(age * speed, frames)) : 0;
					gpu.fallback.push_back({
						Vector3(pos.x, pos.y, pos.z),
						size,
						Vector4(color.red, color.green, color.blue, alpha),
						angleByte,
						frameByte
					});
				}
			}
			if (!gpu.spawns.empty())
				m_renderSnapshot->gpuSystems.push_back(std::move(gpu));
			continue;
		}

		CpuParticleSystemSnapshot cpu;
		cpu.usingSmudge = system->isUsingSmudge();
		if (cpu.usingSmudge && !drawSmudge)
			continue;
		if (!cpu.usingSmudge)
			cpu.texture.Assign_No_Add_Ref(W3DDisplay::m_assetManager->Get_Texture(system->getParticleTypeName().str()));
		cpu.shaderType = system->getShaderType();
		cpu.alignment = system->getParticleAlignment();
		cpu.priority = system->getPriority();
		cpu.volumeParticleDepth = system->getVolumeParticleDepth();
		cpu.systemID = system->getSystemID();
		cpu.usingParticles = system->isUsingParticles();
		cpu.usingStreak = system->isUsingStreak();
		cpu.usingVolumeParticles = system->isUsingVolumeParticles();
		cpu.directedStreak = system->isUsingStreak() && system->getRetailTargetEndpoint();
		cpu.fieldParticle = system->isFieldParticle();
		cpu.gpuMotion = system->usesGpuMotion();
		if (usesSpriteInstances(cpu))
		{
			cpu.firstSprite = static_cast<std::uint32_t>(m_renderSnapshot->sprites.size());
			for (Particle *p = system->getFirstParticle(); p; p = p->m_systemNext)
				addSprite(*m_renderSnapshot, cpu, *system, *p);
			groundFadedSprites |= cpu.shaderType == ParticleSystemInfo::ALPHA &&
				cpu.alignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
			m_renderSnapshot->cpuSystems.push_back(std::move(cpu));
			continue;
		}
		for (Particle *p = system->getFirstParticle(); p; p = p->m_systemNext)
		{
			const Coord3D *pos = p->getPosition();
			const RGBColor *color = p->getColor();
			CpuParticleTuple tuple;
			tuple.pos.Set(pos->x, pos->y, pos->z);
			tuple.size = p->getSize();
			tuple.rgba.Set(color->red, color->green, color->blue, p->getAlpha());
			tuple.angleByte = static_cast<uint8>(p->getAngle() * 255.0f / (2.0f * PI));
			tuple.personality = p->getPersonality();
			if (cpu.usingSmudge && TheSmudgeManager)
				tuple.smudge = TheSmudgeManager->findSmudge(p);
			cpu.particles.push_back(tuple);
		}
		if (!cpu.particles.empty())
			m_renderSnapshot->cpuSystems.push_back(std::move(cpu));
	}
	if (groundFadedSprites)
		prepareParticleHeights(*m_renderSnapshot);
}

UnsignedInt W3DParticleSystemManager::drawGpuParticles(const GpuParticleSystemSnapshot &system, UnsignedInt clientFrame)
{
	if (!system.canDrawGpu || system.spawns.empty() || !system.texture)
		return 0;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return 0;
	loadGpuParticlePass(device);
	if (!m_gpuParticlePass)
		return 0;
	auto *atlas = RetailFX::nativeTexture(system.texture.Peek());
	auto *device8 = DX8Wrapper::_Get_D3D_Device8();
	D3DXMATRIX world, view, projection, inverseView, viewProjection;
	if (!atlas || FAILED(device8->GetTransform(D3DTS_VIEW, &view)) ||
		FAILED(device8->GetTransform(D3DTS_PROJECTION, &projection)) || !D3DXMatrixInverse(&inverseView, nullptr, &view))
		return 0;
	D3DXMatrixIdentity(&world);
	D3DXMatrixMultiply(&viewProjection, &view, &projection);
	const auto fog = RetailFX::fogBindings(device8);
	const auto &settings = system.settings;
	const RetailFX::SetBinding setBinding = [&](const auto &binding, auto values, auto) {
		const auto copy = [&](const auto &registers) {
			std::copy_n(registers.begin(), std::min(registers.size(), values.size()), values.begin());
		};
		if (binding.name == "Draw") copy(settings.draw);
		else if (binding.name == "Update") copy(settings.update);
		else if (binding.name == "Physics") copy(settings.physics);
		else if (binding.name == "Fog") copy(fog);
		else if (binding.name == "World") RetailFX::writeMatrix(values, world);
		else if (binding.name == "View") RetailFX::writeMatrix(values, view);
		else if (binding.name == "ViewI") RetailFX::writeMatrix(values, inverseView);
		else if (binding.name == "WorldViewProjection") RetailFX::writeMatrix(values, viewProjection);
		else if (binding.name == "Time" && !values.empty()) values[0][0] = static_cast<Real>(clientFrame) / 30.0f;
	};
	std::vector<RetailFX::GpuParticleVertex> vertices;
	std::vector<uint16_t> indices;
	const size_t capacity = std::min<size_t>(system.spawns.size(), MAX_POINTS_PER_GROUP);
	vertices.reserve(capacity * 4);
	indices.reserve(capacity * 6);
	UnsignedInt drawn = 0;
	const auto draw = [&] {
		if (!indices.empty() && m_gpuParticlePass->draw(device, atlas, vertices, indices, setBinding,
				system.texture ? system.texture->Peek_D3D_Base_Texture() : nullptr))
			drawn += static_cast<UnsignedInt>(vertices.size() / 4);
		vertices.clear();
		indices.clear();
	};
	for (const auto &spawn : system.spawns)
	{
		const auto base = static_cast<uint16_t>(vertices.size());
		for (unsigned corner = 0; corner < 4; ++corner)
		{
			vertices.push_back({
				{spawn.position.x, spawn.position.y, spawn.position.z, static_cast<Real>(spawn.lifetime)},
				{spawn.velocity.x, spawn.velocity.y, spawn.velocity.z, static_cast<Real>(spawn.createTimestamp)},
				{spawn.seed, static_cast<Real>(corner)}
			});
		}
		for (const unsigned index : {0, 1, 2, 0, 2, 3})
			indices.push_back(static_cast<uint16_t>(base + index));
		if (vertices.size() == MAX_POINTS_PER_GROUP * 4)
			draw();
	}
	draw();
	if (drawn && std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS") &&
		std::find(m_tracedGpuTemplates.begin(), m_tracedGpuTemplates.end(), system.templateName) == m_tracedGpuTemplates.end())
	{
		m_tracedGpuTemplates.push_back(system.templateName);
		std::fprintf(stderr, "[RetailFX] Drew GPUParticle Default (%s, %u)\n", system.templateName.str(), drawn);
	}
	return drawn;
}

UnsignedInt W3DParticleSystemManager::drawGpuFallback(RenderInfoClass &rinfo, const GpuParticleSystemSnapshot &system)
{
	const auto rows = system.gpuFramesPerRow;
	if (system.fallback.empty() || !system.texture || rows > 16 || !std::has_single_bit(rows))
		return 0;
	if (!system.texture->Is_Initialized())
		system.texture->Init();
	if (system.texture->Is_Missing_Texture())
		return 0;
	if (!m_gpuFrameBuffer)
		m_gpuFrameBuffer.Assign_No_Add_Ref(NEW_REF(ShareBufferClass<uint8>, (MAX_POINTS_PER_GROUP, "GpuParticleFrames")));
	m_pointGroup->Set_Texture(system.texture.Peek());
	m_pointGroup->Set_Shader(system.shaderType == ParticleSystemInfo::ADDITIVE ?
		ShaderClass::_PresetAdditiveSpriteShader : ShaderClass::_PresetAlphaSpriteShader);
	m_pointGroup->Set_Flag(PointGroupClass::TRANSFORM, true);
	m_pointGroup->Set_Point_Mode(PointGroupClass::QUADS);
	m_pointGroup->Set_Billboard(true);
	m_pointGroup->Set_Frame_Row_Column_Count_Log2(static_cast<uint8>(std::countr_zero(rows)));
	const auto &bounds = m_currentBoundingBox;
	UnsignedInt count = 0, drawn = 0;
	const auto flush = [&] {
		if (!count)
			return;
		m_pointGroup->Set_Arrays(m_posBuffer, m_RGBABuffer, nullptr, m_sizeBuffer, m_angleBuffer, m_gpuFrameBuffer.Peek(), count);
		m_pointGroup->Render(rinfo);
		drawn += count;
		count = 0;
	};
	for (const auto &particle : system.fallback)
	{
		if (WWMath::Fabs(particle.pos.X - bounds.Center.X) > bounds.Extent.X + particle.size ||
			WWMath::Fabs(particle.pos.Y - bounds.Center.Y) > bounds.Extent.Y + particle.size ||
			WWMath::Fabs(particle.pos.Z - bounds.Center.Z) > bounds.Extent.Z + particle.size)
			continue;
		m_posBuffer->Get_Array()[count] = particle.pos;
		m_sizeBuffer->Get_Array()[count] = particle.size;
		m_RGBABuffer->Get_Array()[count] = particle.rgba;
		m_angleBuffer->Get_Array()[count] = particle.angleByte;
		m_gpuFrameBuffer->Get_Array()[count] = particle.frameByte;
		if (++count == MAX_POINTS_PER_GROUP)
			flush();
	}
	flush();
	m_pointGroup->Set_Frame_Row_Column_Count_Log2(0);
	return drawn;
}

/**
 * Nasty hack to render particles last. Called directly by WW3D::Flush()
 */
void DoParticles( RenderInfoClass &rinfo )
{
	if (TheParticleSystemManager && !W3DLayerFrame::Is_Drawing_Reflection_World())
		TheParticleSystemManager->doParticles(rinfo);
}

void W3DParticleSystemManager::doParticles(RenderInfoClass &rinfo)
{
	RT_ACCESS_READ("Particles.snapshot");
	RT_ACCESS_WRITE("Particles.counters");

	if (m_readyToRender == false)
		return;

	// external mechanism must tell us when it's OK to render again...
	m_readyToRender = false;

	//reset each frame
	/// @todo lorenzen sez: this should be debug only:
	m_onScreenParticleCount = 0;

 	const FrustumClass & frustum = rinfo.Camera.Get_Frustum();
	AABoxClass bbox;

	//Get a bounding box around our visible universe.  Bounded by terrain and the sky
	//so much tighter fitting volume than what's actually visible.  This will cull
	//particles falling under the ground.

 	TheTerrainRenderObject->getMaximumVisibleBox(frustum, &bbox, TRUE);
	m_currentBoundingBox = bbox;

	//@todo lorenzen sez: put these in registers for sure
	Real bcX = bbox.Center.X;
	Real bcY = bbox.Center.Y;
	Real bcZ = bbox.Center.Z;
	Real beX = bbox.Extent.X;
	Real beY = bbox.Extent.Y;
	Real beZ = bbox.Extent.Z;

	unsigned int personalities[MAX_POINTS_PER_GROUP];


	m_fieldParticleCount = 0;

	const Bool drawSmudge = TheSmudgeManager && TheSmudgeManager->getHardwareSupport() && TheGlobalData->m_useHeatEffects;

	if (drawSmudge)
	{
		TheSmudgeManager->resetDraw();
	}

	UnsignedInt pointCount = 0;
	if (m_renderSnapshot)
	{
		const auto &snapshot = *m_renderSnapshot;
		auto *frame = W3DLayerFrame::Active_World();
		auto *spritePass = frame ? frame->Particles() : nullptr;
		const bool spriteDraws = spritePass && !snapshot.sprites.empty() &&
			prepareSpriteBatches(*frame, *spritePass, rinfo.Camera, snapshot, bbox);
		std::uint32_t spriteBatch = 0;
		renderModelParticles(rinfo, snapshot, bbox);
		for (const auto &gpuSys : snapshot.gpuSystems)
		{
			flushParticleBatch(rinfo, pointCount);
			const auto drawn = drawGpuParticles(gpuSys, snapshot.clientFrame);
			m_onScreenParticleCount += drawn ? drawn : drawGpuFallback(rinfo, gpuSys);
		}
		std::vector<const CpuParticleTuple *> visibleParticles;
		for (const auto &sys : snapshot.cpuSystems)
		{
			if (sys.spriteCount)
			{
				flushParticleBatch(rinfo, pointCount);
				const bool field = sys.priority == AREA_EFFECT && sys.fieldParticle;
				if (field || (TheGlobalData->m_displayDebug && !sys.gpuMotion))
				{
					const auto records = std::span<const Render::ParticleRecord>(snapshot.sprites)
						.subspan(sys.firstSprite, sys.spriteCount);
					const auto visible = visibleFieldSprites(sys, records, bbox);
					if (field)
						m_fieldParticleCount += visible;
					m_onScreenParticleCount += visible;
				}
				else
				{
					m_onScreenParticleCount += sys.spriteCount;
				}
				if (spriteDraws && (!sys.gpuMotion || (!m_motionPrepared && m_motionAvailable)))
				{
					const auto &batch = spritePass->Batch(spriteBatch);
					if (batch.sorted)
					{
						if (batch.screen.width && batch.screen.height)
							SortingRendererClass::Insert_Instance({batch.depth, spriteBatch, batch.screen, spriteBatch},
								spritePass, drawSpriteBatch);
					}
					else if (DX8Wrapper::_Is_Triangle_Draw_Enabled())
					{
						DX8Wrapper::Flush_Mesh_Runs();
						drawSpriteBatch(spritePass, spriteBatch);
					}
				}
				++spriteBatch;
				continue;
			}
			AABoxClass streakBounds;
			visibleParticles.clear();
			for (const auto &vp : sys.particles)
			{
				if (sys.directedStreak)
				{
					const AABoxClass pointBounds(vp.pos, Vector3(vp.size, vp.size, vp.size));
					if (visibleParticles.empty())
						streakBounds = pointBounds;
					else
						streakBounds.Add_Box(pointBounds);
					visibleParticles.push_back(&vp);
					continue;
				}
				if (WWMath::Fabs(vp.pos.X - bcX) > (beX + vp.size) ||
					WWMath::Fabs(vp.pos.Y - bcY) > (beY + vp.size) ||
					WWMath::Fabs(vp.pos.Z - bcZ) > (beZ + vp.size))
				{
					continue;
				}
				visibleParticles.push_back(&vp);
			}

			if (visibleParticles.empty() || (sys.directedStreak && CollisionMath::Overlap_Test(frustum, streakBounds) == CollisionMath::OUTSIDE))
				continue;

			if (sys.usingSmudge)
			{
				if (!drawSmudge)
					continue;
				for (const auto *p : visibleParticles)
				{
					if (p->smudge)
						p->smudge->m_draw = true;
				}
				continue;
			}

			const Bool canBatch = sys.usingParticles;
			const Bool batchDone = finishedBatch(sys.shaderType, sys.alignment, sys.texture);
			if (!canBatch || batchDone)
				flushParticleBatch(rinfo, pointCount);
			if (canBatch && m_batchTexture == nullptr)
				initializeBatch(sys.shaderType, sys.alignment, sys.texture);

			UnsignedInt startCount = pointCount;
			Vector3 *posArray = m_posBuffer->Get_Array();
			Real *sizeArray = m_sizeBuffer->Get_Array();
			Vector4 *RGBAArray = m_RGBABuffer->Get_Array();
			uint8 *angleArray = m_angleBuffer->Get_Array();

			for (const auto *p : visibleParticles)
			{
				m_fieldParticleCount += (sys.priority == AREA_EFFECT && sys.fieldParticle);
				personalities[pointCount] = p->personality;
				posArray[pointCount] = p->pos;
				sizeArray[pointCount] = p->size;
				RGBAArray[pointCount] = p->rgba;
				angleArray[pointCount] = p->angleByte;

				if (++pointCount == MAX_POINTS_PER_GROUP)
				{
					if (!canBatch)
						break;
					m_onScreenParticleCount += (pointCount - startCount);
					flushParticleBatch(rinfo, pointCount);
					initializeBatch(sys.shaderType, sys.alignment, sys.texture);
					startCount = 0;
				}
			}

			if (pointCount == startCount)
				continue;

			const UnsignedInt volumeParticleDepth = sys.volumeParticleDepth;

			if (sys.usingStreak && (pointCount >= 2))
			{
				if (sys.directedStreak && std::getenv("GENERALSX_TEST_LIGHTNING"))
				{
					const auto &first = posArray[0];
					const auto &last = posArray[pointCount - 1];
					std::fprintf(stderr, "TEST lightning frame=%u id=%d points=%u first=%.3f,%.3f,%.3f last=%.3f,%.3f,%.3f\n",
						snapshot.clientFrame, sys.systemID, pointCount, first.X, first.Y, first.Z, last.X, last.Y, last.Z);
				}
				m_streakLine->Reset_Line();
				m_streakLine->Set_Texture(sys.texture.Peek());
				if (const auto *shader = spritePreset(sys.shaderType))
					m_streakLine->Set_Shader(*shader);
				m_streakLine->Set_LocsWidthsColors(
					pointCount,
					m_posBuffer->Get_Array(),
					m_sizeBuffer->Get_Array(),
					m_RGBABuffer->Get_Array(),
					&personalities[0]);
				RGBAArray[0].X = 0;
				RGBAArray[0].Y = 0;
				RGBAArray[0].Z = 0;
				RGBAArray[0].W = 0;
				m_streakLine->Render(rinfo);
				m_onScreenParticleCount += (pointCount - startCount);
				pointCount = startCount;
			}
			else if (sys.usingStreak && (pointCount == 1))
			{
				m_onScreenParticleCount += (pointCount - startCount);
				initializeBatch(sys.shaderType, sys.alignment, sys.texture);
				flushParticleBatch(rinfo, pointCount);
				startCount = 0;
			}
			else if (sys.usingVolumeParticles && volumeParticleDepth > DEFAULT_VOLUME_PARTICLE_DEPTH)
			{
				m_pointGroup->Set_Texture(sys.texture.Peek());
				m_pointGroup->Set_Flag(PointGroupClass::TRANSFORM, true);
				if (const auto *shader = spritePreset(sys.shaderType))
					m_pointGroup->Set_Shader(*shader);
				m_pointGroup->Set_Point_Mode(PointGroupClass::QUADS);
				m_pointGroup->Set_Arrays(m_posBuffer, m_RGBABuffer, nullptr, m_sizeBuffer, m_angleBuffer, nullptr, pointCount);
				m_pointGroup->Set_Billboard(sys.alignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD);
				m_pointGroup->Set_Point_Frame(0);
				m_pointGroup->RenderVolumeParticle(rinfo, volumeParticleDepth);
				m_onScreenParticleCount += (pointCount - startCount);
				pointCount = startCount;
			}

			m_onScreenParticleCount += (pointCount - startCount);
		}
	}

	flushParticleBatch(rinfo, pointCount);

	if (TheSnowManager)
		((W3DSnowManager *)TheSnowManager)->render(rinfo);

	if (TheSmudgeManager)
	{
		((W3DSmudgeManager *)TheSmudgeManager)->render(rinfo);
	}
}

Bool W3DParticleSystemManager::finishedBatch(ParticleSystemInfo::ParticleShaderType shaderType,
	ParticleSystemInfo::ParticleAlignmentType alignment, const RefCountPtr<TextureClass>& texture)
{
	return texture.Peek() != m_batchTexture.Peek() ||
		shaderType != m_batchShaderType ||
		alignment != m_batchParticleAlignment;
}

void W3DParticleSystemManager::initializeBatch(ParticleSystemInfo::ParticleShaderType shaderType,
	ParticleSystemInfo::ParticleAlignmentType alignment, const RefCountPtr<TextureClass>& texture)
{
	m_batchTexture = texture;
	m_batchShaderType = shaderType;
	m_batchParticleAlignment = alignment;
}

void W3DParticleSystemManager::flushParticleBatch(RenderInfoClass& rinfo, UnsignedInt& pointCount)
{
	if (pointCount > 0)
	{
		ShaderClass shader;
		if (const auto *preset = spritePreset(m_batchShaderType))
			shader = *preset;

		if (m_batchParticleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_CONFORMING)
		{
			m_terrainParticles->setTexture(m_batchTexture.Peek());
			m_terrainParticles->setShader( shader );
			m_terrainParticles->setArrays( m_posBuffer, m_RGBABuffer, m_sizeBuffer, m_angleBuffer, pointCount );
			m_terrainParticles->setBoundingBox( m_currentBoundingBox );
			m_terrainParticles->render();
		}
		else if (m_batchParticleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD &&
			m_batchShaderType == ParticleSystemInfo::ALPHA &&
			m_billboardParticles &&
			m_billboardParticles->canRenderGroundFaded())
		{
			m_billboardParticles->setTexture(m_batchTexture.Peek());
			m_billboardParticles->setShader(shader);
			m_billboardParticles->setArrays(m_posBuffer, m_RGBABuffer, m_sizeBuffer, m_angleBuffer, pointCount);
			m_billboardParticles->render(rinfo);
		}
		else
		{
			m_pointGroup->Set_Texture(m_batchTexture.Peek());
			m_pointGroup->Set_Shader(shader);
			m_pointGroup->Set_Flag(PointGroupClass::TRANSFORM, true);
			m_pointGroup->Set_Point_Mode(PointGroupClass::QUADS);
			m_pointGroup->Set_Arrays(m_posBuffer, m_RGBABuffer, nullptr, m_sizeBuffer, m_angleBuffer, nullptr, pointCount);
			m_pointGroup->Set_Billboard(m_batchParticleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD);
			m_pointGroup->Set_Point_Frame(0);
			m_pointGroup->Render(rinfo);
		}

		pointCount = 0;
	}

	m_batchTexture.Clear();
	m_batchParticleAlignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
	m_batchShaderType = ParticleSystemInfo::INVALID_SHADER;
}
