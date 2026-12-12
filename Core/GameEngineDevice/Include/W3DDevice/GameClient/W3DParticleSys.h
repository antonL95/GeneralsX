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

// FILE: W3DParticleSys.h /////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <set>
#include <string>
#include "GameClient/ParticleSys.h"
#include "WW3D2/pointgr.h"
#include "WW3D2/streak.h"
#include "WW3D2/rinfo.h"
#include "WWLib/bittype.h"

#include <memory>
#include <vector>

class W3DBillboardParticles;
class W3DTerrainParticles;
namespace RetailFX { class GpuParticlePass; }
struct ParticleRenderSnapshot;
struct GpuParticleSystemSnapshot;
class W3DLayerFrame;

class W3DParticleSystemManager : public ParticleSystemManager
{

public:
	W3DParticleSystemManager();
	virtual ~W3DParticleSystemManager() override;

	virtual void doParticles(RenderInfoClass &rinfo) override;
	virtual void reset() override;
	void prepareDraw();
	void setMotionLayer(W3DLayerFrame *layer);
	bool dispatchMotion();
	bool supportsGpuMotion() const override { return m_motionAvailable; }
	virtual void queueParticleRender() override;
	///< returns the number of particles shown on screen per frame
	virtual Int getOnScreenParticleCount() override { return m_onScreenParticleCount; }

private:
	void prepareMotion();
	void compareShadowMotion();
	bool captureMotion(std::span<ParticleMotion::State> states) override;
	Bool finishedBatch(ParticleSystemInfo::ParticleShaderType shaderType, ParticleSystemInfo::ParticleAlignmentType alignment, const RefCountPtr<TextureClass>& texture);
	void initializeBatch(ParticleSystemInfo::ParticleShaderType shaderType, ParticleSystemInfo::ParticleAlignmentType alignment, const RefCountPtr<TextureClass>& texture);
	void flushParticleBatch(RenderInfoClass& rinfo, UnsignedInt& pointCount);
	void loadGpuParticlePass(void *device);
	UnsignedInt drawGpuParticles(const GpuParticleSystemSnapshot &system, UnsignedInt clientFrame);
	UnsignedInt drawGpuFallback(RenderInfoClass &rinfo, const GpuParticleSystemSnapshot &system);

	enum { MAX_POINTS_PER_GROUP = 512 };

	RefCountPtr<TextureClass> m_batchTexture;
	std::unique_ptr<RetailFX::GpuParticlePass> m_gpuParticlePass;
	std::unique_ptr<ParticleRenderSnapshot> m_renderSnapshot;
	W3DLayerFrame *m_motionLayer = nullptr;
	bool m_motionAvailable = false;
	bool m_motionPrepared = false;
	std::vector<ParticleMotion::Invocation> m_motionInvocations;
	std::vector<ParticleMotion::Step> m_motionSteps;
	std::vector<std::uint32_t> m_motionGenerations;
	std::unordered_map<ParticleSystemID, std::uint64_t> m_motionApplied;
	std::unordered_map<ParticleSystemID, std::uint64_t> m_motionNext;
	std::uint32_t m_motionLiveSlots = 0;
	std::unordered_map<ParticleSystemID, Coord3D> m_motionEmitters;
	UnsignedInt m_motionCompared = 0;
	void *m_gpuEffectDevice = nullptr;
	std::set<std::string> m_preparedModels;
	std::set<std::string> m_preparedTextures;
	RefCountPtr<ShareBufferClass<uint8>> m_gpuFrameBuffer;
	std::vector<AsciiString> m_tracedGpuTemplates;
	PointGroupClass *m_pointGroup;							///< the point group that contains all of the particles
	StreakLineClass *m_streakLine;							///< the streak class that contains all of the streaks
	W3DBillboardParticles *m_billboardParticles;
	W3DTerrainParticles *m_terrainParticles;			///< the terrain-conforming particles renderer
	ShareBufferClass<Vector3> *m_posBuffer;			///< array of particle positions
	ShareBufferClass<Vector4> *m_RGBABuffer;		///< array of particle color and alpha
	ShareBufferClass<float> *m_sizeBuffer;			///< array of particle sizes
	ShareBufferClass<uint8> *m_angleBuffer;			///< array of particle orientations
	AABoxClass m_currentBoundingBox;

	ParticleSystemInfo::ParticleShaderType m_batchShaderType;
	Bool m_readyToRender;											///< if true, it is OK to render
	ParticleSystemInfo::ParticleAlignmentType m_batchParticleAlignment;
};
