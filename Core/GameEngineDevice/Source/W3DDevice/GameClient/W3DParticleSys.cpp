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
#include "Common/RetailFileLayers.h"
#include "GameClient/Color.h"
#include "GameClient/GameClient.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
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

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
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
	std::vector<CpuParticleTuple> particles;
};

struct ParticleRenderSnapshot
{
	UnsignedInt clientFrame = 0;
	std::vector<ModelParticleEntry> models;
	std::vector<GpuParticleSystemSnapshot> gpuSystems;
	std::vector<CpuParticleSystemSnapshot> cpuSystems;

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
		clientFrame = 0;
	}
};

namespace
{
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
}

void W3DParticleSystemManager::prepareDraw()
{
	RT_ACCESS_READ("Particles.list");
	RT_ACCESS_WRITE("Particles.snapshot");
	if (!m_renderSnapshot)
		m_renderSnapshot = std::make_unique<ParticleRenderSnapshot>();
	m_renderSnapshot->clear();
	m_renderSnapshot->clientFrame = TheGameClient ? TheGameClient->getFrame() : 0u;

	const bool retail = RetailFileLayers::enabled();
	if (retail)
	{
		if (auto *device = DX8Wrapper::Get_Effect_Device9())
			loadGpuParticlePass(device);
	}
	if (!W3DDisplay::m_assetManager)
		return;

	using MaterialMode = ParticleSystemTemplate::ModelMaterialMode;
	const bool drawSmudge = TheSmudgeManager && TheSmudgeManager->getHardwareSupport() && TheGlobalData->m_useHeatEffects;

	for (ParticleSystem *system : getAllParticleSystems())
	{
		if (!system || !system->getFirstParticle())
			continue;

		const auto *definition = system->getTemplate();
		const bool usesGpu = retail && !system->isUsingSmudge() && definition && definition->usesGpuDraw();
		const bool usesModel = system->isUsingDrawables() && !usesGpu;

		if (retail && !system->getParticleTypeName().isEmpty() && !system->isUsingSmudge())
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
			if (!retail || system->getParticleTypeName().isEmpty())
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
		if (RetailFileLayers::enabled())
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
				switch (sys.shaderType)
				{
					case ParticleSystemInfo::ADDITIVE:
						m_streakLine->Set_Shader(ShaderClass::_PresetAdditiveSpriteShader);
						break;
					case ParticleSystemInfo::ALPHA:
						m_streakLine->Set_Shader(ShaderClass::_PresetAlphaSpriteShader);
						break;
					case ParticleSystemInfo::ALPHA_TEST:
						m_streakLine->Set_Shader(ShaderClass::_PresetATestSpriteShader);
						break;
					case ParticleSystemInfo::MULTIPLY:
						m_streakLine->Set_Shader(ShaderClass::_PresetMultiplicativeSpriteShader);
						break;
				}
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
				switch (sys.shaderType)
				{
					case ParticleSystemInfo::ADDITIVE:
						m_pointGroup->Set_Shader(ShaderClass::_PresetAdditiveSpriteShader);
						break;
					case ParticleSystemInfo::ALPHA:
						m_pointGroup->Set_Shader(ShaderClass::_PresetAlphaSpriteShader);
						break;
					case ParticleSystemInfo::ALPHA_TEST:
						m_pointGroup->Set_Shader(ShaderClass::_PresetATestSpriteShader);
						break;
					case ParticleSystemInfo::MULTIPLY:
						m_pointGroup->Set_Shader(ShaderClass::_PresetMultiplicativeSpriteShader);
						break;
				}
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
		switch (m_batchShaderType)
		{
			case ParticleSystemInfo::ADDITIVE:
				shader = ShaderClass::_PresetAdditiveSpriteShader;
				break;
			case ParticleSystemInfo::ALPHA:
				shader = ShaderClass::_PresetAlphaSpriteShader;
				break;
			case ParticleSystemInfo::ALPHA_TEST:
				shader = ShaderClass::_PresetATestSpriteShader;
				break;
			case ParticleSystemInfo::MULTIPLY:
				shader = ShaderClass::_PresetMultiplicativeSpriteShader;
				break;
		}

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
