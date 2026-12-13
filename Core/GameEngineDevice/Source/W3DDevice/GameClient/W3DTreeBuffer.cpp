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

// FILE: W3DTreeBuffer.cpp ////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: W3DTreeBuffer.cpp
//
// Created:   John Ahlquist, May 2001
//
// Desc:      Draw buffer to handle all the trees in a scene.
//
//-----------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** Topple options */
// ------------------------------------------------------------------------------------------------
enum
{
	W3D_TOPPLE_OPTIONS_NONE			 = 0x00000000,
	W3D_TOPPLE_OPTIONS_NO_BOUNCE = 0x00000001,  ///< do not bounce when hit the ground
	W3D_TOPPLE_OPTIONS_NO_FX		 = 0x00000002,
	W3D_TOPPLE_OPTIONS_SINK		 = 0x00000004,
	W3D_TOPPLE_OPTIONS_EMPTIED	 = 0x00000008
};
//-----------------------------------------------------------------------------
//         Includes
//-----------------------------------------------------------------------------

#include "GameClient/ClientTime.h"
#include "W3DDevice/GameClient/W3DTreeBuffer.h"
#include "W3DDevice/GameClient/RetailTerrainShadow.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "W3DDevice/GameClient/W3DLayerTerrainScene.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string_view>
#include <WW3D2/assetmgr.h>
#include <WW3D2/ddsfile.h>
#include <WW3D2/texture.h>
#include <WW3D2/hlod.h>
#include "Common/FramePacer.h"
#include "Common/BfmeAssetPath.h"
#include "Common/INIAudit.h"
#include "Common/GameUtility.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/FXList.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/renderstats.h"
#include "d3dx8tex.h"

static constexpr Real TREE_CULL_PAD_CELLS = 12.0f;


// If TEST_AND_BLEND is defined, it will do an alpha test and blend.  Otherwise just alpha test. jba. [5/30/2003]
#define dontTEST_AND_BLEND 1

#define USE_STATIC 1

#define END_OF_PARTITION (-1)

#define DELETED_TREE_TYPE (-2)

/******************************************************************************
						W3DTreeTextureClass
******************************************************************************/
//-----------------------------------------------------------------------------
//         Public Functions
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::W3DTreeTextureClass
//=============================================================================
/** Constructor. Calls parent constructor to create a 16 bit per pixel D3D
texture of the desired height and mip level. */
//=============================================================================
W3DTreeBuffer::W3DTreeTextureClass::W3DTreeTextureClass(unsigned width, unsigned height) :
	TextureClass(width, height,
		WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL )
{
}

//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::update
//=============================================================================
/** Sets the tile bitmap data into the texture.  The tiles are placed with 4
	pixel borders around them, so that when the tiles are scaled and bilinearly
	interpolated, you don't get seams between the tiles.  */
//=============================================================================
int W3DTreeBuffer::W3DTreeTextureClass::update(W3DTreeBuffer *buffer)
{

	//Set to clamp.
	Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
	Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);

	IDirect3DSurface8 *surface_level;
	D3DSURFACE_DESC surface_desc;
	D3DLOCKED_RECT locked_rect;
	DX8_ErrorCode(Peek_D3D_Texture()->GetSurfaceLevel(0, &surface_level));
	DX8_ErrorCode(surface_level->GetDesc(&surface_desc));

	DX8_ErrorCode(surface_level->LockRect(&locked_rect, nullptr, 0));

	Int tilePixelExtent = TILE_PIXEL_EXTENT;
//	Int numRows = surface_desc.Height/(tilePixelExtent+TILE_OFFSET);
#ifdef RTS_DEBUG
	//DASSERT_MSG(tilesPerRow*numRows >= htMap->m_numBitmapTiles,Debug::Format ("Too many tiles."));
	//DEBUG_ASSERTCRASH((Int)surface_desc.Width >= tilePixelExtent*tilesPerRow, ("Bitmap too small."));
#endif
	if (surface_desc.Format == D3DFMT_A8R8G8B8) {
		Int tileNdx;
		Int pixelBytes = 4;
		for (tileNdx=0; tileNdx < buffer->getNumTiles(); tileNdx++) {
			TileData *pTile = buffer->getSourceTile(tileNdx);
			if (!pTile) continue;
			ICoord2D position = pTile->m_tileLocationInTexture;
			if (position.x<0) {
				continue;
			}
			Int i,j;
			for (j=0; j<tilePixelExtent; j++) {
				UnsignedByte *pBGR = pTile->getRGBDataForWidth(tilePixelExtent);
				pBGR += (tilePixelExtent-(1+j))*TILE_BYTES_PER_PIXEL*tilePixelExtent; // invert to match.
				Int row = position.y+j;
				UnsignedByte *pBGRA = ((UnsignedByte*)locked_rect.pBits) +
							(row)*surface_desc.Width*pixelBytes;

				Int column = position.x;
				pBGRA += column*pixelBytes;
				for (i=0; i<tilePixelExtent; i++) {
					// 15 bit color *((Short*)pBGRA) = 0x8000 + ((pBGR[2]>>3)<<10) + ((pBGR[1]>>3)<<5) + (pBGR[0]>>3);
					*((Int *)pBGRA) = (pBGR[3]<<24) + (pBGR[2]<<16) + (pBGR[1]<<8) + (pBGR[0]);
					pBGRA +=pixelBytes;
					pBGR +=TILE_BYTES_PER_PIXEL;
				}
			}
		}

	}
	DX8_ErrorCode(surface_level->UnlockRect());
	DX8Wrapper::Surface_Written(surface_level);
	surface_level->Release();
	DX8_ErrorCode(D3DXFilterTexture(Peek_D3D_Texture(), nullptr, (UINT)0, D3DX_FILTER_BOX));
	if (WW3D::Get_Texture_Reduction()) {
		DX8_ErrorCode(Peek_D3D_Texture()->SetLOD((DWORD)WW3D::Get_Texture_Reduction()));
	}
	return(surface_desc.Height);
}


//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::setLOD
//=============================================================================
/** Sets the lod of the texture to be loaded into the video card.  */
//=============================================================================
void W3DTreeBuffer::W3DTreeTextureClass::setLOD(Int LOD) const
{
	if (Peek_D3D_Texture()) {
		DX8_ErrorCode(Peek_D3D_Texture()->SetLOD((DWORD)LOD));
	}
}
//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::Apply
//=============================================================================
/** Sets the texture as the current D3D texture, and does some custom setup
(standard D3D setup, but beyond the scope of W3D).  */
//=============================================================================
void W3DTreeBuffer::W3DTreeTextureClass::Apply(unsigned int stage)
{
	// Do the base apply.
	TextureClass::Apply(stage);
}
//-----------------------------------------------------------------------------
//         Private Data
//-----------------------------------------------------------------------------

#ifdef TEST_AND_BLEND
// A W3D shader that does alpha, texturing, tests zbuffer, doesn't update zbuffer.
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#define SC_ALPHA_DETAIL_2X ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE2X, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#else
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#define SC_ALPHA_DETAIL_2X ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE2X, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
#endif
static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
static ShaderClass detailAlphaShader2X(SC_ALPHA_DETAIL_2X);


/*
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
*/

/*
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
*/

// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Model shadow handover to tree buffer
// The object trees' shadows carry their own colour on the vertex and their shape in the texture's
// alpha, so this one blends rather than tests: an alpha test would cut the soft edge of a frond off
// at whatever the reference happened to be.
#define SC_MODEL_SHADOW ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass modelShadowShader(SC_MODEL_SHADOW);

#define TREE_SHADOW_ALPHA 90
#define TREE_SHADOW_LIFT 1.0f
#define TREE_SHADOW_MAX_STRETCH 3.0f

static Bool treeShadowStretch(Real &stretchX, Real &stretchY)
{
	stretchX = 0.0f;
	stretchY = 0.0f;
	if (TheW3DShadowManager == nullptr) {
		return false;
	}
	Vector3 &sunPos = TheW3DShadowManager->getLightPosWorld(0);
	if (sunPos.Z <= 1.0f) {
		return false;
	}
	stretchX = -sunPos.X / sunPos.Z;
	stretchY = -sunPos.Y / sunPos.Z;
	Real stretchSq = stretchX*stretchX + stretchY*stretchY;
	if (stretchSq > TREE_SHADOW_MAX_STRETCH*TREE_SHADOW_MAX_STRETCH) {
		Real scale = TREE_SHADOW_MAX_STRETCH / WWMath::SqrtOrigin(stretchSq);
		stretchX *= scale;
		stretchY *= scale;
	}
	return true;
}
//-----------------------------------------------------------------------------
//         Private Functions
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::cull
//=============================================================================
/** Culls the trees, marking the visible flag.  If a tree becomes visible, it sets
it's sortKey */
//=============================================================================
void W3DTreeBuffer::cullMainCamera(const CameraClass *camera)
{
	RT_ACCESS_READ("Terrain.trees");
	if (!camera || !m_initialized || !TheGlobalData->m_useTrees) {
		return;
	}
	cull(camera, 0);
}

void W3DTreeBuffer::cull(const CameraClass *camera, Int kind)
{
	Int curTree;

	const Real cullPad = TREE_CULL_PAD_CELLS * MAP_XY_FACTOR;
	TreeCullView view;
	const Matrix3D &cameraTransform = camera->Get_Transform();
	for (Int row = 0; row < 3; row++) {
		for (Int column = 0; column < 4; column++) {
			view.matrix[row * 4 + column] = cameraTransform[row][column];
		}
	}
	view.horizontalFov = camera->Get_Horizontal_FOV();
	view.verticalFov = camera->Get_Vertical_FOV();
	view.depth = camera->Get_Depth();
	if (m_cullViewValid[kind] && treeCullViewCovers(m_cullView[kind], view, cullPad)) {
		return;
	}
	m_cullView[kind] = view;
	m_cullViewValid[kind] = true;
	RenderStats::add(RenderStats::instance().treeCullPasses);

	// Calculate the vector direction that the camera is looking at.
	const Matrix3D &camera_matrix = camera->Get_Transform();
	float zmod = -1;
	float x = zmod * camera_matrix[0][2] ;
	float y = zmod * camera_matrix[1][2] ;
	float z = zmod * camera_matrix[2][2] ;
	if (kind == 0)
		m_cameraLookAtVector.Set(x,y,z);

	const FrustumClass &cameraFrustum = camera->Get_Frustum();
	const Bool shadowsEnabled = TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes;

	for (curTree=0; curTree<m_numTrees; curTree++) {
		Bool doKey = false;	// We calculate the key when a tree becomes visible.
		SphereClass paddedBounds = m_trees[curTree].bounds;
		paddedBounds.Radius += cullPad;
		Bool visible = !camera->Cull_Sphere(paddedBounds);
		if (!visible && shadowsEnabled) {
			Int type = m_trees[curTree].treeType;
			if (type >= 0 && type < m_numTreeTypes && (m_treeTypes[type].m_doShadow || (TheGlobalData && TheGlobalData->m_shadowsForProps))) {
				// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Keep tree visible if its projected/extruded shadow enters the view frustum
				if (volumeShadowCanReachView(cameraFrustum, paddedBounds, m_trees[curTree].location.Z))
					visible = true;
			}
		}
		m_trees[curTree].viewVisible[kind] = visible;
		visible = m_trees[curTree].viewVisible[0] || m_trees[curTree].viewVisible[1];
		if (visible != m_trees[curTree].visible) {
			m_trees[curTree].visible=visible;
			if (visible && m_trees[curTree].bufferNdx < 0) {
				m_anythingChanged = true;
			}
			if (visible) {
				doKey = true;
			}
		}
		// Also calculate sort key if a tree is visible, and the view changed setting m_updateAllKeys to true.
		if (doKey || (visible&&m_updateAllKeys)) {
			// The sort key is essentially the distance of location in the direction of the
			// camera look at.
			m_trees[curTree].sortKey = Vector3::Dot_Product(m_trees[curTree].location, m_cameraLookAtVector);
		}
	}
	m_updateAllKeys = false;
}
//=============================================================================
// W3DTreeBuffer::getPartitionBucket
//=============================================================================
/** Returns the bucket index into m_areaPartition for a given location. */
//=============================================================================
Int W3DTreeBuffer::getPartitionBucket(const Coord3D &pos) const
{
	Real x = pos.x;
	Real y = pos.y;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xIndex = REAL_TO_INT_FLOOR ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	Int yIndex = REAL_TO_INT_FLOOR ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	DEBUG_ASSERTCRASH(xIndex>=0 && yIndex>=0 && xIndex<PARTITION_WIDTH_HEIGHT && yIndex<PARTITION_WIDTH_HEIGHT, ("Invalid range."));
	return yIndex*PARTITION_WIDTH_HEIGHT + xIndex;
}

//=============================================================================
// W3DTreeBuffer::updateSway
//=============================================================================
void W3DTreeBuffer::updateSway(const BreezeInfo& info)
{
	const ScopedVisualRandom random(VisualRandomStream::TreeSway);
	Int i;
	for	(i=0; i<NUM_SWAY_ENTRIES; i++) {
		Real factor = Cos(i*2.0f*PI/(static_cast<float>(NUM_SWAY_ENTRIES)+1.0f));
		Real angle = info.m_lean + (info.m_intensity  * factor);
		Real S = Sin(angle);
		Real C = Cos(angle);
		m_swayOffsets[i].X = info.m_directionVec.x * S;
		m_swayOffsets[i].Y = info.m_directionVec.y * S;
		m_swayOffsets[i].Z = C - 1.0f;
	}

	Real delta = info.m_randomness * 0.5f;

	for (i=0; i<MAX_SWAY_TYPES; i++) {
		m_curSwayStep[i] = static_cast<float>(NUM_SWAY_ENTRIES) / (Real)info.m_breezePeriod;
		m_curSwayStep[i]	*= GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
		if (m_curSwayStep[i]<0.0f) {
			m_curSwayStep[i] = 0.0f;
		}
		m_curSwayOffset[i] = 0;
		m_curSwayFactor[i] = GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
	}
	m_curSwayVersion = info.m_breezeVersion;
}


/********** GDIFileStream2 class ****************************/
class GDIFileStream2 : public InputStream
{
protected:
	File* m_file;
public:
	GDIFileStream2():m_file(nullptr) {};
	GDIFileStream2(File* pFile):m_file(pFile) {};
	virtual Int read(void *pData, Int numBytes) override {
		return(m_file?m_file->read(pData, numBytes):0);
	};
};

//=============================================================================
// W3DTreeBuffer::updateTexture
//=============================================================================
/** Creates a new texture. */
//=============================================================================
static Int readRetailTreeTiles(const AsciiString& texture, TileData** tiles, Int capacity)
{
	auto path = makeBfmeAssetPath("Art/CompiledTextures/", texture.str());
	if (path.empty())
		return 0;
	path.replace(path.rfind('.') + 1, std::string::npos, "dds");
	FileInfo info;
	constexpr unsigned maxExtent = 2048;
	constexpr unsigned headerSize = 4 + sizeof(LegacyDDSURFACEDESC2);
	if (!TheFileSystem->getFileInfo(path.c_str(), &info) ||
		info.size() <= headerSize || info.size() > maxExtent * maxExtent * 2)
		return 0;

	DDSFileClass dds(path.c_str(), 0);
	if (!dds.Is_Available() || dds.Get_Type() != DDS_TEXTURE)
		return 0;

	const WW3DFormat format = dds.Get_Format();
	if (format != WW3D_FORMAT_DXT1 && format != WW3D_FORMAT_DXT3 && format != WW3D_FORMAT_DXT5)
		return 0;
	const unsigned width = dds.Get_Width(0);
	const unsigned height = dds.Get_Height(0);
	if (!width || !height || width > maxExtent || height > maxExtent ||
		dds.Get_Level_Size(0) > info.size() - headerSize)
		return 0;

	Int columns = 1;
	while (static_cast<unsigned>(columns * TILE_PIXEL_EXTENT) < std::max(width, height))
		columns *= 2;
	if (columns * columns > capacity || !dds.Load())
		return 0;

	constexpr Int pixelSize = TILE_BYTES_PER_PIXEL;
	const unsigned pitch = ((width + 3) & ~3u) * pixelSize;
	std::vector<UnsignedByte> pixels(pitch * ((height + 3) & ~3u));
	dds.Copy_Level_To_Surface(0, WW3D_FORMAT_A8R8G8B8, width, height, pixels.data(), pitch);
	const Int extent = columns * TILE_PIXEL_EXTENT;
	for (Int y = 0; y < columns; ++y)
	{
		for (Int x = 0; x < columns; ++x)
		{
			TileData* tile = MSGNEW("W3DTreeBuffer") TileData;
			tiles[y * columns + x] = tile;
			UnsignedByte* output = tile->getDataPtr();
			for (Int row = 0; row < TILE_PIXEL_EXTENT; ++row)
			{
				const unsigned sourceY = height - 1 - (y * TILE_PIXEL_EXTENT + row) * height / extent;
				for (Int column = 0; column < TILE_PIXEL_EXTENT; ++column)
				{
					const unsigned sourceX = (x * TILE_PIXEL_EXTENT + column) * width / extent;
					std::memcpy(output, &pixels[sourceY * pitch + sourceX * pixelSize], pixelSize);
					output += pixelSize;
				}
			}
		}
	}
	return columns;
}

void W3DTreeBuffer::prepareDraw()
{
	if (TheGlobalData->m_useTrees)
	{
		loadPendingTexture();
		if (m_anythingChanged && m_initialized && m_indexTree[0] && m_vertexTree[0])
			createTreeShadow();
	}
	if (m_numTrees > 0)
		if (auto *device = DX8Wrapper::Get_Effect_Device9())
			loadVegetationPass(device);
}

void W3DTreeBuffer::createTreeShadow()
{
	if (m_shadow || !TheW3DProjectedShadowManager)
		return;
	Shadow::ShadowTypeInfo shadowInfo;
	shadowInfo.allowUpdates = FALSE;
	shadowInfo.allowWorldAlign = TRUE;
	shadowInfo.m_type = (ShadowType)SHADOW_DECAL;
	shadowInfo.m_sizeX = 20;
	shadowInfo.m_sizeY = 20;
	m_shadow = TheW3DProjectedShadowManager->createDecalShadow(&shadowInfo);
}

void W3DTreeBuffer::loadPendingTexture()
{
	if (!m_needToUpdateTexture)
		return;
	m_needToUpdateTexture = false;
	updateTexture();
}

void W3DTreeBuffer::loadVegetationPass(void *device)
{
	if (m_vegetationInitialized)
		return;
	m_vegetationInitialized = true;
	if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/vegetation.fxo"))
		m_vegetationPass = RetailFX::NativePass::makeVegetation(device, *effect, DX8Wrapper::Create_Effect_Shader9);
	if (!m_vegetationPass)
		std::fprintf(stderr, "[RetailFX] Could not load Vegetation Default\n");
}

void W3DTreeBuffer::updateTexture()
{

	const Int MAX_TEX_WIDTH = 2048;

	Int i, j;
	Int maxHeight = 0;
	const Int maxTilesPerRow = MAX_TEX_WIDTH/(TILE_PIXEL_EXTENT);

	REF_PTR_RELEASE(m_treeTexture);

	Bool availableGrid[maxTilesPerRow][maxTilesPerRow];
	Int row, column;
	for (row=0; row<maxTilesPerRow; row++) {
		for (column=0; column<maxTilesPerRow; column++) {
			availableGrid[row][column] = true;
		}
	}

	for (i=0; i<m_numTiles; i++) {
		REF_PTR_RELEASE (m_sourceTiles[i]);
	}
	m_numTiles = 0;
	File *theFile = nullptr;
	const Int tileCapacity = maxTilesPerRow * maxTilesPerRow;
	for (i=0; i<m_numTreeTypes; i++) {
		char texturePath[ _MAX_PATH ];
		m_treeTypes[i].m_numTiles = 0;
		{
			TTreeType& type = m_treeTypes[i];
			type.m_halfTile = FALSE;
			for (j = 0; j < i; ++j)
			{
				if (m_treeTypes[j].m_data->m_textureName.compareNoCase(type.m_data->m_textureName) == 0)
					break;
			}
			if (j < i)
			{
				type.m_tileWidth = m_treeTypes[j].m_tileWidth;
				type.m_halfTile = m_treeTypes[j].m_halfTile;
				continue;
			}

			const Int width = readRetailTreeTiles(type.m_data->m_textureName, m_sourceTiles + m_numTiles, tileCapacity - m_numTiles);
			if (width)
			{
				type.m_firstTile = m_numTiles;
				type.m_tileWidth = width;
				type.m_numTiles = width * width;
				m_numTiles += type.m_numTiles;
				continue;
			}
		}
		snprintf( texturePath, ARRAY_SIZE(texturePath), "%s%s", TERRAIN_TGA_DIR_PATH, m_treeTypes[i].m_data->m_textureName.str() );
		theFile = TheFileSystem->openFile( texturePath, File::READ|File::BINARY);
		if (theFile==nullptr) {
			snprintf( texturePath, ARRAY_SIZE(texturePath), "%s%s", TGA_DIR_PATH, m_treeTypes[i].m_data->m_textureName.str() );
			theFile = TheFileSystem->openFile( texturePath, File::READ|File::BINARY);
		}
		if (theFile != nullptr) {
			GDIFileStream2 theStream(theFile);
			InputStream *pStr = &theStream;
			Bool halfTile;
			Bool isLegacyGrid = false;
			Int numTiles = WorldHeightMap::countTiles(pStr, &halfTile, 0, &isLegacyGrid);
			Int width;
			for (width = 10; width >= 1; width--) {
				if (numTiles >= width*width) {
					numTiles = width*width;
					break;
				}
			}
			Bool texFound = false;
			for	(j=0; j<i; j++) {
				if (m_treeTypes[j].m_data->m_textureName.compareNoCase(m_treeTypes[i].m_data->m_textureName)==0) {
					m_treeTypes[i].m_firstTile = 0;
					m_treeTypes[i].m_tileWidth = width;
					m_treeTypes[i].m_numTiles = 0;
					texFound = true;
					break;
				}
			}
			if (texFound) {
				theFile->close();
				continue;
			}
			if (m_numTiles+numTiles<=tileCapacity) {
				theFile->seek(0, File::START);
				m_treeTypes[i].m_firstTile = m_numTiles;
				m_treeTypes[i].m_tileWidth = width;
				m_treeTypes[i].m_numTiles = numTiles;
				m_treeTypes[i].m_halfTile = halfTile;
				WorldHeightMap::readTiles(pStr, m_sourceTiles+m_treeTypes[i].m_firstTile, width, isLegacyGrid);
				m_numTiles += numTiles;
			} else {
				m_treeTypes[i].m_firstTile = 0;
				m_treeTypes[i].m_tileWidth = 0;
				m_treeTypes[i].m_numTiles = 0;
			}
			theFile->close();
		} else {
			if (INIAudit::isEnabled())
				INIAudit::record("error", "Missing tree texture", m_treeTypes[i].m_data->m_textureName.str(), 0);
			else
				DEBUG_CRASH(("Could not find texture %s", m_treeTypes[i].m_data->m_textureName.str()));
			m_treeTypes[i].m_firstTile = 0;
			m_treeTypes[i].m_tileWidth = 0;
			m_treeTypes[i].m_numTiles = 0;
		}
	}

	Int tmpWidth = 8;
	while (tmpWidth*tmpWidth<m_numTiles) {
		tmpWidth*=2;
	}
	Int tilesPerRow = tmpWidth;
	m_textureWidth = tmpWidth*TILE_PIXEL_EXTENT;

	if (m_textureWidth>MAX_TEX_WIDTH) {
		m_textureWidth = 64;
		m_textureHeight = 64;
		if (m_treeTexture==nullptr) {
			m_treeTexture = new TextureClass("missing.tga");
		}
		DEBUG_CRASH(("Too many trees in a scene."));
		return;
	}

	for (i=0; i<m_numTiles; i++) {
		if (m_sourceTiles[i]) {
			m_sourceTiles[i]->m_tileLocationInTexture.x = -1;
			m_sourceTiles[i]->m_tileLocationInTexture.y = -1;
		}
	}

	/* put the tree tiles into the texture */
	Int texClass;
	Int tileWidth;
	for (tileWidth = tilesPerRow; tileWidth>0; tileWidth--) {
		for (texClass=0; texClass<m_numTreeTypes; texClass++) {
			Int width = m_treeTypes[texClass].m_tileWidth;
			if (width != tileWidth) continue;
			Bool texFound = false;
			for	(i=0; i<texClass; i++) {
				if (m_treeTypes[i].m_data->m_textureName.compareNoCase(m_treeTypes[texClass].m_data->m_textureName)==0) {
					m_treeTypes[texClass].m_textureOrigin.x = m_treeTypes[i].m_textureOrigin.x;
					m_treeTypes[texClass].m_textureOrigin.y = m_treeTypes[i].m_textureOrigin.y;
					texFound = true;
					break;
				}
			}
			if (texFound) {
				continue;
			}

			// Find an available block of space.
			Bool found = false;
			for (row=0; row<(tilesPerRow-width)+1 && !found; row++) {
				for (column=0; column<(tilesPerRow-width)+1 && !found; column++) {
					if (availableGrid[row][column]) {
						Bool open = true;
						for (i=0; i<width && open; i++) {
							for (j=0; j<width&&open; j++) {
								if (!availableGrid[row+j][column+i]) {
									open = false;
								}
							}
						}
						if (open)
							found = true;
						if (open)
							break;
					}
				}
				if (found) break;
			}
			if (!found) {
				m_treeTypes[texClass].m_textureOrigin.x = 0;
				m_treeTypes[texClass].m_textureOrigin.y = 0;
				continue;
			}

			Int xOrigin = column*(TILE_PIXEL_EXTENT);
			Int yOrigin = row*(TILE_PIXEL_EXTENT);
			m_treeTypes[texClass].m_textureOrigin.x = xOrigin;
			m_treeTypes[texClass].m_textureOrigin.y = yOrigin;
			Int classHeight = yOrigin + width*TILE_PIXEL_EXTENT;
			if (maxHeight < classHeight) maxHeight = classHeight;

			for (i=0; i<width; i++) {
				for (j=0; j<width; j++) {
					availableGrid[row+j][column+i] = false;
					Int baseNdx = m_treeTypes[texClass].m_firstTile + i + j*width;
					Int x = xOrigin + i*TILE_PIXEL_EXTENT;
					Int y = yOrigin + ((width-j)-1)*TILE_PIXEL_EXTENT;
					m_sourceTiles[baseNdx]->m_tileLocationInTexture.x = x;
					m_sourceTiles[baseNdx]->m_tileLocationInTexture.y = y;
				}
			}
		}
	}
	DEBUG_ASSERTCRASH(maxHeight<=m_textureWidth, ("Bad max height."));
	W3DTreeTextureClass *tex = new W3DTreeTextureClass((DWORD)m_textureWidth, (DWORD)m_textureWidth);
	m_textureHeight = tex->update(this);

	m_treeTexture = tex;

	for (i=0; i<m_numTiles; i++) {
		REF_PTR_RELEASE (m_sourceTiles[i]);
	}
	//	m_treeTexture = NEW_REF (TextureClass, (m_treeTypes[0].m_textureName.str()));

}

/**Adjust the resolution of tree texture uploaded to the video card.  The system memory
version always remains at full resolution.  Someone should probably optimize this at
some point since it wastes a lot of system memory on low-end systems. -MW
*/
void W3DTreeBuffer::castRetailShadows(RetailTerrainShadow &shadow)
{
	if (!TheGlobalData->m_useTrees)
		return;
	for (Int i = 0; i < m_numTrees; ++i)
	{
		const auto &tree = m_trees[i];
		if (tree.treeType < 0 || tree.treeType >= m_numTreeTypes ||
			!shadow.contains(tree.bounds.Center, tree.bounds.Radius))
			continue;
		const auto &type = m_treeTypes[tree.treeType];
		if (!type.m_mesh || (!type.m_doShadow && !TheGlobalData->m_shadowsForProps))
			continue;
		const Real c = tree.cos * tree.scale;
		const Real s = tree.sin * tree.scale;
		Matrix3D transform;
		transform.Set(Vector3(c, s, 0), Vector3(-s, c, 0), Vector3(0, 0, tree.scale),
			Vector3(c * type.m_offset.X - s * type.m_offset.Y,
				s * type.m_offset.X + c * type.m_offset.Y, type.m_offset.Z));
		if (tree.m_toppleState != TOPPLE_UPRIGHT)
		{
			Matrix3D toppled;
			Matrix3D::Multiply(tree.m_mtx, transform, &toppled);
			transform = toppled;
		}
		else
			transform.Set_Translation(transform.Get_Translation() + tree.location);
		shadow.castMesh(*type.m_mesh, transform, TRUE);
	}
}

void W3DTreeBuffer::setTextureLOD(Int lod)
{
	if (m_treeTexture)
		((W3DTreeTextureClass*)m_treeTexture)->setLOD(lod);
}

//=============================================================================
// W3DTreeBuffer::doLighting
//=============================================================================
/** Calculates the diffuse lighting as affected by dynamic lighting. */
//=============================================================================
UnsignedInt W3DTreeBuffer::doLighting(const Vector3 *normal,
															const GlobalData::TerrainLighting	*objectLighting,
															const Vector3 *emissive, UnsignedInt vertDiffuse, Real scale) const
{

	Real shadeR, shadeG, shadeB;
	Real shade;
	shadeR = objectLighting[0].ambient.red+emissive->X;	//only the first light contributes to ambient
	shadeG = objectLighting[0].ambient.green+emissive->Y;
	shadeB = objectLighting[0].ambient.blue+emissive->Z;

	Int i;
	for	(i=0; i<MAX_GLOBAL_LIGHTS; i++) {
		Vector3 lightDirection(objectLighting[i].lightPos.x, objectLighting[i].lightPos.y, objectLighting[i].lightPos.z);
		lightDirection.Normalize();
		Vector3 lightRay(-lightDirection.X, -lightDirection.Y, -lightDirection.Z);
		shade = Vector3::Dot_Product(lightRay, *normal);

		if (shade > 1.0) shade = 1.0;
		if(shade < 0.0f) shade = 0.0f;
		shadeR += shade*objectLighting[i].diffuse.red;
		shadeG += shade*objectLighting[i].diffuse.green;
		shadeB += shade*objectLighting[i].diffuse.blue;
	}

	shadeR *= scale;
	shadeG *= scale;
	shadeB *= scale;

	if (shadeR > 1.0) shadeR = 1.0;
	if(shadeR < 0.0f) shadeR = 0.0f;
	if (shadeG > 1.0) shadeG = 1.0;
	if(shadeG < 0.0f) shadeG = 0.0f;
	if (shadeB > 1.0) shadeB = 1.0;
	if(shadeB < 0.0f) shadeB = 0.0f;

	if (vertDiffuse!=0xFFFFFFFF) {
		shade = vertDiffuse&0xff; //blue;
		shadeB *= shade/255.0f;
		shade = (vertDiffuse>>8)&0xFF; // green;
		shadeG *= shade/255.0f;
		shade = (vertDiffuse>>16)&0xFF; // red;
		shadeR *= shade/255.0f;
	}

	shadeR*=255.0f;
	shadeG*=255.0f;
	shadeB*=255.0f;
	const Real alpha = 255.0;
	return REAL_TO_UNSIGNEDINT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16) | ((Int)alpha << 24);

}

//=============================================================================
// W3DTreeBuffer::loadTreesInVertexAndIndexBuffers
//=============================================================================
/** Loads the trees into the vertex buffer for drawing. */
//=============================================================================
namespace
{
struct PrecomputedTreeLight
{
	Vector3 ray;
	Real r;
	Real g;
	Real b;
};

UnsignedInt doLightingPrecomputed(const Vector3 *normal,
	const PrecomputedTreeLight *lights,
	const GlobalData::TerrainLighting &ambientLight,
	const Vector3 *emissive, UnsignedInt vertDiffuse, Real scale)
{
	Real shadeR = ambientLight.ambient.red + emissive->X;
	Real shadeG = ambientLight.ambient.green + emissive->Y;
	Real shadeB = ambientLight.ambient.blue + emissive->Z;

	for (Int i = 0; i < MAX_GLOBAL_LIGHTS; i++) {
		Real shade = Vector3::Dot_Product(lights[i].ray, *normal);
		if (shade > 1.0) shade = 1.0;
		if (shade < 0.0f) shade = 0.0f;
		shadeR += shade * lights[i].r;
		shadeG += shade * lights[i].g;
		shadeB += shade * lights[i].b;
	}

	shadeR *= scale;
	shadeG *= scale;
	shadeB *= scale;

	if (shadeR > 1.0) shadeR = 1.0;
	if (shadeR < 0.0f) shadeR = 0.0f;
	if (shadeG > 1.0) shadeG = 1.0;
	if (shadeG < 0.0f) shadeG = 0.0f;
	if (shadeB > 1.0) shadeB = 1.0;
	if (shadeB < 0.0f) shadeB = 0.0f;

	if (vertDiffuse != 0xFFFFFFFF) {
		Real shade = vertDiffuse & 0xff;
		shadeB *= shade / 255.0f;
		shade = (vertDiffuse >> 8) & 0xFF;
		shadeG *= shade / 255.0f;
		shade = (vertDiffuse >> 16) & 0xFF;
		shadeR *= shade / 255.0f;
	}

	shadeR *= 255.0f;
	shadeG *= 255.0f;
	shadeB *= 255.0f;
	const Real alpha = 255.0;
	return REAL_TO_UNSIGNEDINT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16) | ((Int)alpha << 24);
}
}

void W3DTreeBuffer::loadTreesInVertexAndIndexBuffers(RefRenderObjListIterator *pDynamicLightsIterator)
{
	if (!m_indexTree[0] || !m_vertexTree[0] || !m_initialized) {
		return;
	}
	if (!m_anythingChanged) {
		return;
	}

	RenderStats::add(RenderStats::instance().treeRebuilds);
	createTreeShadow();

	for (Int t = 0; t < m_numTrees; t++) {
		m_trees[t].bufferNdx = -1;
	}
	m_anythingChanged = false;
	Int curTree=0;
	Int bNdx;
	const GlobalData::TerrainLighting *objectLighting = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay];
	PrecomputedTreeLight precomputedLights[MAX_GLOBAL_LIGHTS];
	for (Int li = 0; li < MAX_GLOBAL_LIGHTS; li++) {
		Vector3 lightDirection(objectLighting[li].lightPos.x, objectLighting[li].lightPos.y, objectLighting[li].lightPos.z);
		lightDirection.Normalize();
		precomputedLights[li].ray.Set(-lightDirection.X, -lightDirection.Y, -lightDirection.Z);
		precomputedLights[li].r = objectLighting[li].diffuse.red;
		precomputedLights[li].g = objectLighting[li].diffuse.green;
		precomputedLights[li].b = objectLighting[li].diffuse.blue;
	}
	for (bNdx=0; bNdx<MAX_BUFFERS && m_vertexTree[bNdx]; bNdx++) {
		auto &retailVertices = m_retailVertices[bNdx];
		auto &retailIndices = m_retailIndices[bNdx];
		auto &reflectionVertices = m_reflectionVertices[bNdx];
		retailVertices.clear();
		retailIndices.clear();
		reflectionVertices.clear();
		m_curNumTreeVertices[bNdx] = 0;
		m_curNumTreeIndices[bNdx] = 0;
		m_retailDirtyVertexBegin[bNdx] = 0;
		m_retailDirtyVertexEnd[bNdx] = 0;
		if (curTree >= m_numTrees) {
			m_retailBufferRevision[bNdx] = 0;
			break;
		}
		VertexFormatXYZNDUV1 *vb;
		UnsignedShort *ib;
		// Lock the buffers.
	#ifdef USE_STATIC
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexTree[bNdx], 0);
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], 0);
	#else
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexTree[bNdx], D3DLOCK_DISCARD);
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], D3DLOCK_DISCARD);
	#endif
		vb=(VertexFormatXYZNDUV1*)lockVtxBuffer.Get_Vertex_Array();
		ib = lockIdxBuffer.Get_Index_Array();
		// Add to the index buffer & vertex buffer.
		Vector2 lookAtVector(m_cameraLookAtVector.X, m_cameraLookAtVector.Y);
		lookAtVector.Normalize();
		// We draw from back to front, so we put the indexes in the buffer
		// from back to front.
		UnsignedShort *curIb = ib;

		VertexFormatXYZNDUV1 *curVb = vb;




		for ( ;curTree<m_numTrees;curTree++) {
			Int type = m_trees[curTree].treeType;
			// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Bounds check type and validate m_mesh and m_data
			if (type<0 || type>=m_numTreeTypes || m_treeTypes[type].m_mesh == nullptr || m_treeTypes[type].m_data == nullptr) {
				continue; // Deleted tree, invalid type, missing mesh or missing data. [6/9/2003]
			}
			if (m_treeTypes[type].m_tileWidth == 0)
				continue;
			if (!m_trees[curTree].visible) continue;
			Real scale = m_trees[curTree].scale;
			Vector3 loc = m_trees[curTree].location;
			Real theSin = m_trees[curTree].sin;
			Real theCos = m_trees[curTree].cos;

			Bool doVertexLighting = true;

			Vector3 emissive(0.0f,0.0f,0.0f);
			MaterialInfoClass * matInfo = m_treeTypes[type].m_mesh->Get_Material_Info();
			if (matInfo) {
				VertexMaterialClass *vertMat = matInfo->Peek_Vertex_Material(0);
				if (vertMat) {
					vertMat->Get_Emissive(&emissive);
				}
			}
			REF_PTR_RELEASE(matInfo);


			Int startVertex = m_curNumTreeVertices[bNdx];
			Int i;
			Int numVertex = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Count();
			Vector3 *pVert = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Array();



			// If we happen to have too many trees, stop.
			if (m_curNumTreeVertices[bNdx]+numVertex+2>= MAX_TREE_VERTEX) {
				break;
			}
			Int numIndex = m_treeTypes[type].m_mesh->Peek_Model()->Get_Polygon_Count();
			const TriIndex *pPoly = m_treeTypes[type].m_mesh->Peek_Model()->Get_Polygon_Array();
			if (m_curNumTreeIndices[bNdx]+3*numIndex+6 >= MAX_TREE_INDEX) {
				break;
			}
			m_trees[curTree].firstIndex = startVertex;
			m_trees[curTree].bufferNdx = bNdx;

			const Vector2*uvs=m_treeTypes[type].m_mesh->Peek_Model()->Get_UV_Array_By_Index(0);

			const Vector3*normals = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Normal_Array();
			const unsigned *vecDiffuse = m_treeTypes[type].m_mesh->Peek_Model()->Get_Color_Array(0, false);

			Int diffuse = 0;
			if (normals == nullptr) {
				doVertexLighting = false;
				Vector3 normal(0.0f,0.0f,1.0f);
				diffuse = doLightingPrecomputed(&normal, precomputedLights, objectLighting[0], &emissive, 0xFFFFFFFF, 1.0f);
			}

			Real Uscale = m_treeTypes[type].m_tileWidth * (Real)TILE_PIXEL_EXTENT / (Real)m_textureWidth;
			Real Vscale = m_treeTypes[type].m_tileWidth * (Real)TILE_PIXEL_EXTENT / (Real)m_textureHeight;
			Real UOffset = m_treeTypes[type].m_textureOrigin.x/(Real)m_textureWidth;
			Real VOffset = m_treeTypes[type].m_textureOrigin.y/(Real)m_textureHeight;
			if (m_treeTypes[type].m_halfTile) {
				Uscale *= 0.5f;
				Vscale *= 0.5f;
				VOffset += (TILE_PIXEL_EXTENT/2) / (Real)m_textureHeight;
			}
			for (i=0; i<numVertex; i++) {
				if (m_curNumTreeVertices[bNdx] >= MAX_TREE_VERTEX)
					break;

				// Update the uv values.  The W3D models each have their own texture, and
				// we use one texture with all images in one, so we have to change the uvs to
				// match.
				Real U, V;
				U = uvs[i].U;
				V = uvs[i].V;

				if (U>1.0f) U=1.0f;
				if (U<0.0f) U=0.0f;
				if (V>1.0f) V=1.0f;
				if (V<0.0f) V=0.0f;

				curVb->u1 = U*Uscale + UOffset;
				curVb->v1 = V*Vscale + VOffset;
				Real x = pVert[i].X;
				Real y = pVert[i].Y;


				Vector3 vLoc;
				x += m_treeTypes[type].m_offset.X;
				y += m_treeTypes[type].m_offset.Y;
				vLoc.X = x*scale*theCos - y*scale*theSin;
				vLoc.Y = y*scale*theCos + x*scale*theSin;
				vLoc.Z = pVert[i].Z*scale;
				vLoc.Z += m_treeTypes[type].m_offset.Z;

				if (m_trees[curTree].m_toppleState != TOPPLE_UPRIGHT) {
					Matrix3D::Transform_Vector(m_trees[curTree].m_mtx, vLoc, &vLoc);
				} else {
					if (m_trees[curTree].pushAside>0.0f) {
						vLoc.X += pVert[i].Z * m_trees[curTree].pushAside * m_trees[curTree].pushAsideCos * m_treeTypes[type].m_data->m_maxOutwardMovement;
						vLoc.Y += pVert[i].Z * m_trees[curTree].pushAside * m_trees[curTree].pushAsideSin* m_treeTypes[type].m_data->m_maxOutwardMovement;
					}
					vLoc.X += loc.X;
					vLoc.Y += loc.Y;
					vLoc.Z += loc.Z;
				}


				curVb->x = vLoc.X;
				curVb->y = vLoc.Y;
				curVb->z = vLoc.Z;
				curVb->nx = m_trees[curTree].swayType;
				curVb->ny = 1.0f - m_treeTypes[type].m_data->m_darkening*m_trees[curTree].pushAside;
				curVb->nz = loc.Z;
				Vector3 normal(0.0f, 0.0f, 1.0f);
				if (normals) {
					normal.X = normals[i].X*theCos - normals[i].Y*theSin;
					normal.Y = normals[i].Y*theCos + normals[i].X*theSin;
					normal.Z = normals[i].Z;
				}
				const UnsignedInt vertexDiffuse = vecDiffuse ? vecDiffuse[i] : 0xffffffffu;
				if (doVertexLighting) {
					curVb->diffuse = doLightingPrecomputed(&normal, precomputedLights, objectLighting[0], &emissive,
														vertexDiffuse, 1.0f);
				} else {
					curVb->diffuse = diffuse;
				}
				{
					const bool upright = m_trees[curTree].m_toppleState == TOPPLE_UPRIGHT;
					if (!upright && normals)
						Matrix3D::Rotate_Vector(m_trees[curTree].m_mtx, normals[i], &normal);
					retailVertices.push_back({{vLoc.X, vLoc.Y, vLoc.Z}, {normal.X, normal.Y, normal.Z},
						{curVb->u1, curVb->v1}, {upright ? static_cast<float>(m_trees[curTree].swayType) : 0.0f, loc.Z}, vertexDiffuse});
				}
				curVb++;
				m_curNumTreeVertices[bNdx]++;
			}

			for (i=0; i<numIndex; i++) {
				if (m_curNumTreeIndices[bNdx]+4 > MAX_TREE_INDEX)
					break;
				*curIb++ = startVertex + pPoly[i].I;
				*curIb++ = startVertex + pPoly[i].J;
				*curIb++ = startVertex + pPoly[i].K;
				m_curNumTreeIndices[bNdx]+=3;
			}
		}
		retailIndices.assign(ib, curIb);
		reflectionVertices.assign(vb, curVb);
		m_retailBufferRevision[bNdx] = m_nextRetailBufferRevision++;
	}

}

void W3DTreeBuffer::updateVertexBuffer()
{
	if (!m_indexTree[0] || !m_vertexTree[0] || !m_initialized) {
		return;
	}
	bool batchHasMovers[MAX_BUFFERS] = {};
	bool anyMover = false;
	for (Int curTree = 0; curTree < m_numTrees; curTree++) {
		const Int bNdx = m_trees[curTree].bufferNdx;
		if (bNdx < 0 || bNdx >= MAX_BUFFERS) {
			continue;
		}
		if (m_trees[curTree].pushAsideDelta == 0.0f && m_trees[curTree].m_toppleState == TOPPLE_UPRIGHT &&
				!BitIsSet(m_trees[curTree].m_options, W3D_TOPPLE_OPTIONS_EMPTIED)) {
			continue;
		}
		batchHasMovers[bNdx] = true;
		anyMover = true;
	}
	if (!anyMover) {
		return;
	}
	Int bNdx;
	for	(bNdx = 0; bNdx<MAX_BUFFERS; bNdx++) {
		if (m_curNumTreeIndices[bNdx]==0) {
			break;
		}
		if (!batchHasMovers[bNdx]) {
			continue;
		}
		VertexFormatXYZNDUV1 *vb;
	#ifdef USE_STATIC
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], 0);
	#else
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], D3DLOCK_DISCARD);
	#endif
		vb=(VertexFormatXYZNDUV1*)lockVtxBuffer.Get_Vertex_Array();
		if (!vb) {
			continue;
		}

		VertexFormatXYZNDUV1 *curVb;
		auto &retailVertices = m_retailVertices[bNdx];
		auto &reflectionVertices = m_reflectionVertices[bNdx];
		std::uint32_t dirtyBegin = static_cast<std::uint32_t>(retailVertices.size());
		std::uint32_t dirtyEnd = 0;

		Int curTree;
		for (curTree=0; curTree<m_numTrees; curTree++) {
			if (m_trees[curTree].bufferNdx!=bNdx) {
				continue;
			}
			Int type = m_trees[curTree].treeType;
			if (type<0 || type>=m_numTreeTypes || m_treeTypes[type].m_mesh == nullptr || m_treeTypes[type].m_data == nullptr) {
				continue;
			}
			if (m_trees[curTree].pushAsideDelta==0.0f && m_trees[curTree].m_toppleState == TOPPLE_UPRIGHT &&
					!BitIsSet(m_trees[curTree].m_options, W3D_TOPPLE_OPTIONS_EMPTIED)) {
				continue;
			}
			Real scale = m_trees[curTree].scale;
			Vector3 loc = m_trees[curTree].location;
			Real theSin = m_trees[curTree].sin;
			Real theCos = m_trees[curTree].cos;
			DEBUG_ASSERTCRASH(type>=0 && m_treeTypes[type].m_mesh!=nullptr, ("Invalid tree type or mesh."));

			Int startVertex = m_trees[curTree].firstIndex;
			curVb = vb+startVertex;
			Int i;
			Int numVertex = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Count();
			Vector3 *pVert = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Array();
			const bool toppled = m_trees[curTree].m_toppleState != TOPPLE_UPRIGHT;
			const Vector3 *normals = toppled ? m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Normal_Array() : nullptr;

			if (startVertex >= 0 && numVertex > 0) {
				const auto treeBegin = static_cast<std::uint32_t>(startVertex);
				const auto treeEnd = static_cast<std::uint32_t>(startVertex + numVertex);
				if (treeBegin < dirtyBegin) dirtyBegin = treeBegin;
				if (treeEnd > dirtyEnd) dirtyEnd = treeEnd;
			}

			for (i=0; i<numVertex; i++) {
				Real x = pVert[i].X;
				Real y = pVert[i].Y;


				Vector3 vLoc;
				x += m_treeTypes[type].m_offset.X;
				y += m_treeTypes[type].m_offset.Y;
				vLoc.X = x*scale*theCos - y*scale*theSin;
				vLoc.Y = y*scale*theCos + x*scale*theSin;
				vLoc.Z = pVert[i].Z*scale;
				vLoc.Z += m_treeTypes[type].m_offset.Z;

				if (toppled) {
					m_trees[curTree].m_mtx.Transform_Vector(m_trees[curTree].m_mtx, vLoc, &vLoc);
				} else {
					if (m_trees[curTree].pushAside>0.0f) {
						vLoc.X += pVert[i].Z * m_trees[curTree].pushAside * m_trees[curTree].pushAsideCos * m_treeTypes[type].m_data->m_maxOutwardMovement;
						vLoc.Y += pVert[i].Z * m_trees[curTree].pushAside * m_trees[curTree].pushAsideSin* m_treeTypes[type].m_data->m_maxOutwardMovement;
					}
					vLoc.X += loc.X;
					vLoc.Y += loc.Y;
					vLoc.Z += loc.Z;
				}

				curVb->x = vLoc.X;
				curVb->y = vLoc.Y;
				curVb->z = vLoc.Z;
				curVb->ny = 1.0f - m_treeTypes[type].m_data->m_darkening*m_trees[curTree].pushAside;
				const auto index = static_cast<size_t>(startVertex + i);
				if (index < reflectionVertices.size()) {
					reflectionVertices[index].x = vLoc.X;
					reflectionVertices[index].y = vLoc.Y;
					reflectionVertices[index].z = vLoc.Z;
					reflectionVertices[index].ny = curVb->ny;
				}
				if (index < retailVertices.size()) {
					auto &vertex = retailVertices[index];
					vertex.position[0] = vLoc.X;
					vertex.position[1] = vLoc.Y;
					vertex.position[2] = vLoc.Z;
					if (toppled) {
						vertex.sway[0] = 0.0f;
						if (normals) {
							Vector3 normal;
							Matrix3D::Rotate_Vector(m_trees[curTree].m_mtx, normals[i], &normal);
							vertex.normal[0] = normal.X;
							vertex.normal[1] = normal.Y;
							vertex.normal[2] = normal.Z;
						}
					}
				}
				curVb++;
			}
		}
		if (dirtyEnd > dirtyBegin) {
			if (m_retailDirtyVertexEnd[bNdx] > m_retailDirtyVertexBegin[bNdx]) {
				m_retailDirtyVertexBegin[bNdx] = std::min(m_retailDirtyVertexBegin[bNdx], dirtyBegin);
				m_retailDirtyVertexEnd[bNdx] = std::max(m_retailDirtyVertexEnd[bNdx], dirtyEnd);
			} else {
				m_retailDirtyVertexBegin[bNdx] = dirtyBegin;
				m_retailDirtyVertexEnd[bNdx] = dirtyEnd;
			}
			m_retailBufferRevision[bNdx] = m_nextRetailBufferRevision++;
		}
	}
}

//-----------------------------------------------------------------------------
//         Public Functions
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::~W3DTreeBuffer
//=============================================================================
/** Destructor. Releases w3d assets. */
//=============================================================================
W3DTreeBuffer::~W3DTreeBuffer()
{
	freeTreeBuffers();
	releaseModelShadows();
	REF_PTR_RELEASE(m_treeTexture);
	Int i;
	for (i=0; i<MAX_TYPES; i++) {
		REF_PTR_RELEASE(m_treeTypes[i].m_mesh);
	}

	delete m_shadow;
	m_shadow = nullptr;
}

//=============================================================================
// W3DTreeBuffer::W3DTreeBuffer
//=============================================================================
/** Constructor. Sets m_initialized to true if it finds the w3d models it needs
for the trees. */
//=============================================================================
W3DTreeBuffer::W3DTreeBuffer()
{
	m_initialized = false;
	Int i;
	for	(i=0; i<MAX_BUFFERS; i++) {
		m_vertexTree[i] = nullptr;
		m_indexTree[i] = nullptr;
		m_curNumTreeVertices[i]=0;
		m_curNumTreeIndices[i]=0;
	}
	m_treeTexture = nullptr;
	m_dwTreeVertexShader = 0;
	m_dwTreePixelShader = 0;
	m_numModelShadows = 0;
	m_numShadowTextures = 0;
	for (Int msIdx = 0; msIdx < MAX_MODEL_SHADOWS; ++msIdx) {
		m_modelShadows[msIdx].drawableID = INVALID_DRAWABLE_ID;
		m_modelShadows[msIdx].numMesh = 0;
		m_modelShadows[msIdx].visible = false;
		m_modelShadows[msIdx].baseZ = 0.0f;
		for (Int k = 0; k < 4; ++k) {
			m_modelShadows[msIdx].mesh[k] = nullptr;
			m_modelShadows[msIdx].texNdx[k] = -1;
		}
	}
	for (Int stIdx = 0; stIdx < MAX_SHADOW_TEXTURES; ++stIdx) {
		m_shadowTextures[stIdx] = nullptr;
	}
	clearAllTrees();
	allocateTreeBuffers();
	m_initialized = true;
	m_curSwayVersion = -1;
	for (Int sIdx = 0; sIdx < MAX_SWAY_TYPES; ++sIdx)
	{
		m_curSwayOffset[sIdx] = 0.0f;
		m_curSwayStep[sIdx] = 0.0f;
		m_curSwayFactor[sIdx] = 0.0f;
		m_preparedSwayFactor[sIdx].Set(0.0f, 0.0f, 0.0f);
	}

	m_shadow = nullptr;

}


//=============================================================================
// W3DTreeBuffer::freeTreeBuffers
//=============================================================================
/** Frees the index and vertex buffers. */
//=============================================================================
void W3DTreeBuffer::freeTreeBuffers()
{
	m_vegetationPass.reset();
	m_vegetationInitialized = false;
	m_tracedVegetation = false;
	Int i;
	for	(i=0; i<MAX_BUFFERS; i++) {
		REF_PTR_RELEASE(m_vertexTree[i]);
		REF_PTR_RELEASE(m_indexTree[i]);
		m_reflectionVertices[i].clear();
		m_retailBufferRevision[i] = 0;
		m_retailDirtyVertexBegin[i] = 0;
		m_retailDirtyVertexEnd[i] = 0;
	}

	if (m_dwTreePixelShader)
		DX8Wrapper::_Get_D3D_Device8()->DeletePixelShader(m_dwTreePixelShader);
	m_dwTreePixelShader = 0;

	if (m_dwTreeVertexShader)
		DX8Wrapper::_Get_D3D_Device8()->DeleteVertexShader(m_dwTreeVertexShader);
	m_dwTreeVertexShader = 0;
}

//=============================================================================
// W3DTreeBuffer::unitMoved
//=============================================================================
/** Check to see if a unit collided with a tree/grass/bush. */
//=============================================================================
void W3DTreeBuffer::unitMoved(Object *unit)
{
	if (unit->isKindOf(KINDOF_IMMOBILE)) {
		// This is the initial positioning of the object, and we don't care. jba. [6/5/2003]
		return;
	}
	Real radius = unit->getGeometryInfo().getMajorRadius();
	if (unit->getGeometryInfo().getGeomType()==GEOMETRY_BOX) {
		if (radius>unit->getGeometryInfo().getMinorRadius()) {
			radius = unit->getGeometryInfo().getMinorRadius();
		}
	}
	// Value to assume for the tree radius.
#define TREE_RADIUS_APPROX 7.0f
	radius += TREE_RADIUS_APPROX;

	Coord3D pos = *unit->getPosition();
	Real x = pos.x-radius;
	Real y = pos.y-radius;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xIndex = REAL_TO_INT_FLOOR ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	Int yIndex = REAL_TO_INT_FLOOR ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	DEBUG_ASSERTCRASH(xIndex>=0 && yIndex>=0 && xIndex<PARTITION_WIDTH_HEIGHT && yIndex<PARTITION_WIDTH_HEIGHT, ("Invalid range."));

	x = pos.x+radius;
	y = pos.y+radius;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xMax = REAL_TO_INT_CEIL ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	Int yMax = REAL_TO_INT_CEIL ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (static_cast<float>(PARTITION_WIDTH_HEIGHT)-0.1f) );
	DEBUG_ASSERTCRASH(xMax>=0 && yMax>=0 && xMax<=PARTITION_WIDTH_HEIGHT && yMax<=PARTITION_WIDTH_HEIGHT, ("Invalid range."));
	Int i, j;
	for (i=xIndex; i<xMax; i++) {
		for (j=yIndex; j<yMax; j++) {
			Int treeNdx = m_areaPartition[i + PARTITION_WIDTH_HEIGHT*j];
			while (treeNdx != END_OF_PARTITION) {
				// paranoia [7/7/2003]
				if (treeNdx<0 || treeNdx>=m_numTrees) {
					DEBUG_CRASH(("Invalid index."));
					break;
				}
				// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Bounds check treeType and null check m_data to prevent SIGSEGV
				Int treeType = m_trees[treeNdx].treeType;
				if (treeType < 0 || treeType >= m_numTreeTypes) {
					treeNdx = m_trees[treeNdx].nextInPartition;
					continue;	//  Tree is deleted or invalid. [7/11/2003]
				}
				const W3DTreeDrawModuleData *treeData = m_treeTypes[treeType].m_data;
				if (treeData == nullptr) {
					treeNdx = m_trees[treeNdx].nextInPartition;
					continue;
				}
				Coord3D delta;
				delta.set(m_trees[treeNdx].location.X, m_trees[treeNdx].location.Y, m_trees[treeNdx].location.Z );
				delta.sub(pos);
				if (radius*radius>delta.lengthSqr()) {
					if (treeData->m_framesToMoveOutward>1) {
						pushAsideTree(m_trees[treeNdx].drawableID, &pos, unit->getUnitDirectionVector2D(), unit->getID());
					}
				}
				treeNdx = m_trees[treeNdx].nextInPartition;
			}
		}
	}


}

//=============================================================================
// W3DTreeBuffer::allocateTreeBuffers
//=============================================================================
/** Allocates the index and vertex buffers. */
//=============================================================================
void W3DTreeBuffer::allocateTreeBuffers()
{
	Int i;
	const Int bufferCount = MAX_BUFFERS;
	for	(i=0; i<bufferCount; i++) {
	#ifdef USE_STATIC
		m_vertexTree[i]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZNDUV1,MAX_TREE_VERTEX+4,DX8VertexBufferClass::USAGE_DEFAULT));
		m_indexTree[i]=NEW_REF(DX8IndexBufferClass,(MAX_TREE_INDEX+4, DX8IndexBufferClass::USAGE_DEFAULT));
	#else
		m_vertexTree[i]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZNDUV1,MAX_TREE_VERTEX+4,DX8VertexBufferClass::USAGE_DYNAMIC));
		m_indexTree[i]=NEW_REF(DX8IndexBufferClass,(MAX_TREE_INDEX+4, DX8IndexBufferClass::USAGE_DYNAMIC));
	#endif
		m_curNumTreeVertices[i]=0;
		m_curNumTreeIndices[i]=0;
	}
	// TheSuperHackers @bugfix arcticdolphin 09/10/2026 Refill the new buffers after a device reset.
	m_anythingChanged = true;
	m_cullViewValid[0] = m_cullViewValid[1] = false;

		//shader decleration
	// DX8_FVF_XYZNDUV1
	DWORD Declaration[] =
	{
		D3DVSD_STREAM( 0 ),
		D3DVSD_REG( 0, D3DVSDT_FLOAT3 ),  // Position
		D3DVSD_REG( 1, D3DVSDT_FLOAT3 ),  // Normal
		D3DVSD_REG( 2, D3DVSDT_D3DCOLOR), // Diffuse color
		D3DVSD_REG( 7, D3DVSDT_FLOAT2 ),  // Tex coord
		D3DVSD_END()
	};

	HRESULT hr;
	hr = W3DShaderManager::LoadAndCreateD3DShader("shaders\\Trees.vso", &Declaration[0], 0, true, &m_dwTreeVertexShader);
	if (FAILED(hr))
		return;

	hr = W3DShaderManager::LoadAndCreateD3DShader("shaders\\Trees.pso", &Declaration[0], 0, false, &m_dwTreePixelShader);
	if (FAILED(hr))
		return;
}

//=============================================================================
// W3DTreeBuffer::clearAllTrees
//=============================================================================
//=============================================================================
// W3DTreeBuffer::releaseModelShadows
//=============================================================================
/** Releases model shadow mesh and texture references. */
//=============================================================================
void W3DTreeBuffer::releaseModelShadows()
{
	for (Int j = 0; j < m_numModelShadows; j++) {
		for (Int k = 0; k < m_modelShadows[j].numMesh; k++) {
			REF_PTR_RELEASE(m_modelShadows[j].mesh[k]);
		}
	}
	m_numModelShadows = 0;
	for (Int j = 0; j < m_numShadowTextures; j++) {
		REF_PTR_RELEASE(m_shadowTextures[j]);
	}
	m_numShadowTextures = 0;
}

//=============================================================================
// W3DTreeBuffer::clearAllTrees
//=============================================================================
/** Removes all trees. */
//=============================================================================
void W3DTreeBuffer::clearAllTrees()
{
	releaseModelShadows();

	m_numTrees=0;
	m_bounds.lo.x = m_bounds.lo.y = 0;
	m_bounds.hi.x = m_bounds.hi.y = 1;
	REF_PTR_RELEASE(m_treeTexture);
	m_curNumTreeIndices[0]=0;
	for (Int b = 0; b < MAX_BUFFERS; b++) {
		m_retailBufferRevision[b] = 0;
		m_retailDirtyVertexBegin[b] = 0;
		m_retailDirtyVertexEnd[b] = 0;
	}
	m_anythingChanged = true;
	m_cullViewValid[0] = m_cullViewValid[1] = false;
	Int i;
	for (i=0; i<MAX_TYPES; i++) {
		REF_PTR_RELEASE(m_treeTypes[i].m_mesh);
	}
	for (i=0; i<PARTITION_WIDTH_HEIGHT*PARTITION_WIDTH_HEIGHT; i++) {
		m_areaPartition[i] = END_OF_PARTITION;
	}
	m_numTreeTypes = 0;
}

//=============================================================================
// W3DTreeBuffer::removeTree
//=============================================================================
/** Removes a tree.  */
//=============================================================================
void W3DTreeBuffer::removeTree(DrawableID id)
{
	RT_ACCESS_WRITE("Terrain.trees");
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			m_trees[i].location = Vector3(0,0,0);
			m_trees[i].treeType = DELETED_TREE_TYPE;
			// Translate the bounding sphere of the model.
			m_trees[i].bounds.Center = Vector3(0,0,0);
			m_trees[i].bounds.Radius = 1;
			m_anythingChanged = true;
		}
	}
}

void W3DTreeBuffer::removeTreeAt(const Coord3D& pos)
{
	RT_ACCESS_WRITE("Terrain.trees");
	if (TTree* tree = findTreeAt(pos))
	{
		tree->treeType = DELETED_TREE_TYPE;
		m_anythingChanged = true;
	}
}

void W3DTreeBuffer::fellTreeAt(const Coord3D& pos, const Coord3D& harvesterPos)
{
	if (TTree* tree = findTreeAt(pos))
	{
		Coord3D direction;
		direction.set(pos.x - harvesterPos.x, pos.y - harvesterPos.y, 0);
		applyTopplingForce(tree, &direction, 0, W3D_TOPPLE_OPTIONS_NONE);
	}
}

void W3DTreeBuffer::sinkTree(TTree& tree, const W3DTreeDrawModuleData& data, Real timeScale)
{
	if (tree.m_sinkFramesLeft <= 0.0f) {
		tree.treeType = DELETED_TREE_TYPE;
		m_anythingChanged = true;
	}
	const Real sinkDistancePerFrame = (data.m_sinkFrames > 0) ? (data.m_sinkDistance / data.m_sinkFrames) : 0.0f;
	tree.m_sinkFramesLeft -= timeScale;
	tree.location.Z -= sinkDistancePerFrame * timeScale;
	tree.m_mtx.Set_Translation(tree.location);
	m_anyPushChanged = true;
}

void W3DTreeBuffer::sinkTreeAt(const Coord3D& pos)
{
	TTree* tree = findTreeAt(pos);
	if (!tree)
		return;
	const W3DTreeDrawModuleData* data = m_treeTypes[tree->treeType].m_data;
	if (data == nullptr)
	{
		tree->treeType = DELETED_TREE_TYPE;
		m_anythingChanged = true;
		return;
	}
	tree->m_options |= W3D_TOPPLE_OPTIONS_EMPTIED;
	tree->m_sinkFramesLeft = data->m_sinkFrames;
}

Bool W3DTreeBuffer::getTreeHeight(const Coord3D& pos, Real radius, Real& height) const
{
	Real nearest = radius * radius;
	Bool found = FALSE;
	for (Int i = 0; i < m_numTrees; ++i)
	{
		const TTree& tree = m_trees[i];
		if (tree.treeType < 0 || tree.treeType >= m_numTreeTypes)
			continue;
		const Real dx = tree.location.X - pos.x;
		const Real dy = tree.location.Y - pos.y;
		const Real distance = dx * dx + dy * dy;
		if (distance <= nearest)
		{
			nearest = distance;
			height = tree.location.Z;
			found = TRUE;
		}
	}
	return found;
}

const TTree* W3DTreeBuffer::findNearestPushableTree(const Coord3D& pos) const
{
	const TTree* nearest = nullptr;
	Real nearestDistance = 0.0f;
	for (Int i = 0; i < m_numTrees; ++i)
	{
		const TTree& tree = m_trees[i];
		if (tree.treeType < 0 || tree.treeType >= m_numTreeTypes)
			continue;
		const W3DTreeDrawModuleData* data = m_treeTypes[tree.treeType].m_data;
		if (!data || data->m_framesToMoveOutward <= 1)
			continue;
		const Real dx = tree.location.X - pos.x;
		const Real dy = tree.location.Y - pos.y;
		const Real distance = dx * dx + dy * dy;
		if (!nearest || distance < nearestDistance)
		{
			nearest = &tree;
			nearestDistance = distance;
		}
	}
	return nearest;
}

Bool W3DTreeBuffer::pushNearestTree(const Coord3D& pos)
{
	const TTree* tree = findNearestPushableTree(pos);
	if (!tree)
		return FALSE;
	const Coord3D pusher{tree->location.X - 1.0f, tree->location.Y, tree->location.Z};
	const Coord3D direction{0.0f, 1.0f, 0.0f};
	pushAsideTree(tree->drawableID, &pusher, &direction, INVALID_ID);
	return TRUE;
}

Bool W3DTreeBuffer::getNearestTreePush(const Coord3D& pos, Coord3D& location, Real& amount) const
{
	const TTree* tree = findNearestPushableTree(pos);
	if (!tree)
		return FALSE;
	location.set(tree->location.X, tree->location.Y, tree->location.Z);
	amount = tree->pushAside;
	return TRUE;
}

TTree* W3DTreeBuffer::findTreeAt(const Coord3D& pos)
{
	for (Int i = 0; i < m_numTrees; ++i)
	{
		TTree& tree = m_trees[i];
		if (tree.treeType >= 0 && tree.treeType < m_numTreeTypes &&
			tree.location.X == pos.x && tree.location.Y == pos.y && tree.location.Z == pos.z)
			return &tree;
	}
	return nullptr;
}

//=============================================================================
// W3DTreeBuffer::removeTree
//=============================================================================
/** Removes any trees that would be under a building.  */
//=============================================================================
void W3DTreeBuffer::removeTreesForConstruction(const Coord3D* pos, const GeometryInfo& geom, Real angle )
{
	// Just iterate all trees, as even non-collidable ones get removed. jba. [7/11/2003]
	Int i;
	for (i=0; i<m_numTrees; i++) {
		// small, height,							radius,									minor radius
		if (m_trees[i].treeType < 0) {
			continue; // already deleted. jba [7/11/2003]
		}
		GeometryInfo info(GEOMETRY_CYLINDER, false, 5*TREE_RADIUS_APPROX, 2*TREE_RADIUS_APPROX, 2*TREE_RADIUS_APPROX);
		Coord3D treePos;
		treePos.set(m_trees[i].location.X, m_trees[i].location.Y, m_trees[i].location.Z);
		if (ThePartitionManager->geomCollidesWithGeom( pos, geom, angle, &treePos, info, 0.0f)) {
			// remove it [7/11/2003]
			m_trees[i].treeType = DELETED_TREE_TYPE;
			m_anythingChanged = true;
		}
	}
}


//=============================================================================
// W3DTreeBuffer::addTreeTypes
//=============================================================================
/** Adds a type of tree (model & texture). */
//=============================================================================
// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Return -1 on error so caller knows addTreeType failed
Int W3DTreeBuffer::addTreeType(const W3DTreeDrawModuleData *data)
{
	if (data == nullptr) {
		return -1;
	}
	if (m_numTreeTypes>=MAX_TYPES) {
		DEBUG_CRASH(("Too many kinds of trees in map.  Reduce kinds of trees, or raise tree limit. jba."));
		return -1;
	}
	m_needToUpdateTexture = true;

	m_treeTypes[m_numTreeTypes].m_mesh = nullptr;

	RenderObjClass *robj=WW3DAssetManager::Get_Instance()->Create_Render_Obj(data->m_modelName.str());

	if (robj==nullptr) {
		DEBUG_CRASH(("Unable to find model for tree %s", data->m_modelName.str()));
		return -1;
	}
	AABoxClass box;

	robj->Get_Obj_Space_Bounding_Box(box);
	Vector3 offset(0,0,0);
	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD) {
		RenderObjClass *hlod = robj;
		robj = hlod->Get_Sub_Object(0);
		const Matrix3D& xfm = robj->Get_Bone_Transform(0);
		xfm.Get_Translation(&offset);
		REF_PTR_RELEASE(hlod);
	}

	if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
		m_treeTypes[m_numTreeTypes].m_mesh = (MeshClass*)robj;

	if (m_treeTypes[m_numTreeTypes].m_mesh==nullptr) {
		DEBUG_CRASH(("Tree %s is not simple mesh. Tell artist to re-export. Don't Ignore!!!", data->m_modelName.str()));
		return -1;
	}

	Int numVertex = m_treeTypes[m_numTreeTypes].m_mesh->Peek_Model()->Get_Vertex_Count();
	Vector3 *pVert = m_treeTypes[m_numTreeTypes].m_mesh->Peek_Model()->Get_Vertex_Array();

	SphereClass bounds(pVert, numVertex);
	bounds.Center += offset;
	m_treeTypes[m_numTreeTypes].m_bounds = bounds;
	m_treeTypes[m_numTreeTypes].m_textureOrigin.x = 0;
	m_treeTypes[m_numTreeTypes].m_textureOrigin.y = 0;
	m_treeTypes[m_numTreeTypes].m_data = data;
	m_treeTypes[m_numTreeTypes].m_offset = offset;
	m_treeTypes[m_numTreeTypes].m_shadowSize = (box.Extent.X + box.Extent.Y); // Average extent * 2. jba.
	m_treeTypes[m_numTreeTypes].m_doShadow = data->m_doShadow;
	m_numTreeTypes++;
	return m_numTreeTypes-1;
}

//=============================================================================
// W3DTreeBuffer::addTree
//=============================================================================
/** Adds a tree.  Name is the W3D model name, supported models are
ALPINE, DECIDUOUS and SHRUB. */
//=============================================================================
Bool W3DTreeBuffer::addTree(DrawableID id, Coord3D location, Real scale, Real angle,
								Real randomScaleAmount, const W3DTreeDrawModuleData *data)
{
	if (m_numTrees >= MAX_TREES) {
		return FALSE;
	}
	// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Guard data != nullptr
	if (!m_initialized || data == nullptr) {
		return FALSE;
	}
	Int treeType = DELETED_TREE_TYPE;
	Int i;
	for (i=0; i<m_numTreeTypes; i++) {
		if (m_treeTypes[i].m_data &&
				m_treeTypes[i].m_data->m_modelName.compareNoCase(data->m_modelName)==0 &&
				m_treeTypes[i].m_data->m_textureName.compareNoCase(data->m_textureName)==0) {
			treeType = i;
			break;
		}
	}
	if (treeType<0) {
		treeType = addTreeType(data);
		if (treeType<0) {
			return FALSE;
		}
		m_needToUpdateTexture = true;
	}
	if (data->m_framesToMoveOutward > 2 || data->m_doTopple) {
		// Trees/grass that topples or gets pushed aside (outward) gets put in the area partition. jba [7/7/2003]
		Short bucket = getPartitionBucket(location);
		m_trees[m_numTrees].nextInPartition = m_areaPartition[bucket];
		m_areaPartition[bucket] = m_numTrees;
	} else {
		m_trees[m_numTrees].nextInPartition = END_OF_PARTITION;
	}

	const ScopedVisualRandom random(VisualRandomStream::TreeSway);
	Real randomScale = GameClientRandomValueReal( 1.0f - randomScaleAmount, 1.0f+ randomScaleAmount );
	m_trees[m_numTrees].sin = WWMath::Sin(angle);
	m_trees[m_numTrees].cos = WWMath::Cos(angle);
	if (randomScaleAmount>0.0f) {
		// Randomizes the scale and orientation of trees.
		m_trees[m_numTrees].scale = scale*randomScale;
	} else {
		// Don't randomly scale & orient
		m_trees[m_numTrees].scale = scale;
	}
	m_trees[m_numTrees].location = Vector3(location.x, location.y, location.z);
	m_trees[m_numTrees].treeType = treeType;
	// Translate the bounding sphere of the model.
	m_trees[m_numTrees].bounds = m_treeTypes[treeType].m_bounds;
	m_trees[m_numTrees].bounds.Center *= m_trees[m_numTrees].scale;
	m_trees[m_numTrees].bounds.Radius *= m_trees[m_numTrees].scale;
	m_trees[m_numTrees].bounds.Center += m_trees[m_numTrees].location;
	// Initially set it invisible.  cull will update it's visibility flag.
	m_trees[m_numTrees].visible = false;
	m_trees[m_numTrees].viewVisible[0] = m_trees[m_numTrees].viewVisible[1] = false;
	m_cullViewValid[0] = m_cullViewValid[1] = false;
	m_trees[m_numTrees].drawableID = id;

	m_trees[m_numTrees].firstIndex = 0;
	m_trees[m_numTrees].bufferNdx = -1;

	m_trees[m_numTrees].swayType = GameClientRandomValue(1, MAX_SWAY_TYPES);
	m_trees[m_numTrees].pushAside = 0;
	m_trees[m_numTrees].lastFrameUpdated = 0;
	m_trees[m_numTrees].pushAsideSource = INVALID_ID;
	m_trees[m_numTrees].pushAsideDelta = 0;
	m_trees[m_numTrees].pushAsideCos = 1;
	m_trees[m_numTrees].pushAsideSin = 1;
	m_trees[m_numTrees].m_toppleState = TOPPLE_UPRIGHT;
	m_numTrees++;
	return TRUE;
}

//=============================================================================
// W3DTreeBuffer::updateTreePosition
//=============================================================================
/** Updates a tree's position */
//=============================================================================
Bool W3DTreeBuffer::updateTreePosition(DrawableID id, Coord3D location, Real angle)
{
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			m_trees[i].location = Vector3(location.x, location.y, location.z);
			m_trees[i].sin = WWMath::Sin(angle);
			m_trees[i].cos = WWMath::Cos(angle);
			// Translate the bounding sphere of the model.
			m_trees[i].bounds = m_treeTypes[m_trees[i].treeType].m_bounds;
			m_trees[i].bounds.Center *= m_trees[i].scale;
			m_trees[i].bounds.Radius *= m_trees[i].scale;
			m_trees[i].bounds.Center += m_trees[i].location;
			m_anythingChanged = true;
			m_cullViewValid[0] = m_cullViewValid[1] = false;
			return true;
		}
	}
	return false;
}

//=============================================================================
// W3DTreeBuffer::pushAsideTree
//=============================================================================
/** Push sideways tree or grass. */
//=============================================================================
void W3DTreeBuffer::pushAsideTree(DrawableID id, const Coord3D *pusherPos,
																	const Coord3D *pusherDirection, ObjectID pusherID )
{
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Validate treeType and treeData before dereferencing
			Int treeType = m_trees[i].treeType;
			if (treeType < 0 || treeType >= m_numTreeTypes) {
				return;
			}
			const W3DTreeDrawModuleData *treeData = m_treeTypes[treeType].m_data;
			if (treeData == nullptr || treeData->m_framesToMoveOutward == 0) {
				return;
			}
			UnsignedInt lastFrame = m_trees[i].lastFrameUpdated;
			m_trees[i].lastFrameUpdated = TheGameLogic->getFrame();
			if(m_trees[i].pushAsideSource == pusherID) {
				if (m_trees[i].lastFrameUpdated - lastFrame < static_cast<UnsignedInt>(ClientTime::logicFramesFromClientFrames(3)))
					return; // already pushing. [5/28/2003]
			}

			if(m_trees[i].pushAside != 0.0f) {
				return; // already pushing. [5/28/2003]
			}
			m_trees[i].pushAsideSource = pusherID;
			Coord3D delta;
			delta.set(m_trees[i].location.X, m_trees[i].location.Y, m_trees[i].location.Z);
			delta.sub(*pusherPos);

			if (pusherDirection->x*delta.y - pusherDirection->y*delta.x > 0.0f) {
				m_trees[i].pushAsideCos = -pusherDirection->y;
				m_trees[i].pushAsideSin = pusherDirection->x;
			} else {
				m_trees[i].pushAsideCos = pusherDirection->y;
				m_trees[i].pushAsideSin = -pusherDirection->x;
			}
			m_anyPushChanged = true;
			m_trees[i].pushAsideDelta = 1.0f/(Real)treeData->m_framesToMoveOutward;
		}
	}
}

DECLARE_PERF_TIMER(Tree_Render)

bool W3DTreeBuffer::drawRetailVegetation(Int batch, const Vector3 *sway, CameraClass *camera)
{
	if (!TheTerrainRenderObject || ShaderClass::Is_Backface_Culling_Inverted() ||
		m_retailVertices[batch].size() != static_cast<size_t>(m_curNumTreeVertices[batch]) ||
		m_retailIndices[batch].size() != static_cast<size_t>(m_curNumTreeIndices[batch]))
		return false;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!device || !shroud || !shroud->getTextureWidth() || !shroud->getTextureHeight() ||
		shroud->getCellWidth() <= 0 || shroud->getCellHeight() <= 0)
		return false;
	loadVegetationPass(device);
	if (!m_vegetationPass)
		return false;

	auto *device8 = DX8Wrapper::_Get_D3D_Device8();
	D3DXMATRIX view, projection, inverseView, viewProjection, world;
	if (FAILED(device8->GetTransform(D3DTS_VIEW, &view)) || FAILED(device8->GetTransform(D3DTS_PROJECTION, &projection)) ||
		!D3DXMatrixInverse(&inverseView, nullptr, &view))
		return false;
	D3DXMatrixMultiply(&viewProjection, &view, &projection);
	D3DXMatrixIdentity(&world);
	const auto fog = RetailFX::fogBindings(device8);
	const float scaleU = 1.0f / (shroud->getCellWidth() * static_cast<float>(shroud->getTextureWidth()));
	const float scaleV = 1.0f / (shroud->getCellHeight() * static_cast<float>(shroud->getTextureHeight()));
	const RetailFX::Register shroudUV{scaleU, scaleV, (shroud->getCellWidth() - shroud->getDrawOriginX()) * scaleU,
		(shroud->getCellHeight() - shroud->getDrawOriginY()) * scaleV};
	const auto *lighting = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay];
	RetailFX::Register directionalLights[MAX_GLOBAL_LIGHTS * 2];
	for (size_t i = 0; i < MAX_GLOBAL_LIGHTS; ++i) {
		const auto &light = lighting[i];
		Vector3 direction(-light.lightPos.x, -light.lightPos.y, -light.lightPos.z);
		direction.Normalize();
		directionalLights[i * 2] = {light.diffuse.red, light.diffuse.green, light.diffuse.blue, 0.0f};
		directionalLights[i * 2 + 1] = {direction.X, direction.Y, direction.Z, 0.0f};
	}
	const auto setBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> values, std::span<int>) {
		if (values.empty())
			return;
		const auto &name = binding.name;
		if (name == "WorldViewProjection")
			RetailFX::writeMatrix(values, viewProjection);
		else if (name == "World")
			RetailFX::writeMatrix(values, world);
		else if (name == "ViewI")
			RetailFX::writeMatrix(values, inverseView);
		else if (name == "Shroud")
			values[0] = shroudUV;
		else if (name == "Cloud")
			values[0] = W3DShaderManager::getRetailCloudUV();
		else if (name == "Fog")
			std::copy_n(fog.begin(), std::min(fog.size(), values.size()), values.begin());
		else if (name == "AmbientLightColor")
			values[0] = {lighting[0].ambient.red, lighting[0].ambient.green, lighting[0].ambient.blue, 0.0f};
		else if (name == "DirectionalLight") {
			const size_t pairs = std::min(values.size() / 2, static_cast<size_t>(MAX_GLOBAL_LIGHTS));
			std::copy_n(directionalLights, pairs * 2, values.begin());
		} else if (name == "SwayOffsets") {
			values[0] = {};
			for (size_t i = 1; i < std::min(values.size(), static_cast<size_t>(MAX_SWAY_TYPES + 1)); ++i)
				values[i] = {sway[i - 1].X, sway[i - 1].Y, sway[i - 1].Z, 0.0f};
		} else if (name == "PointLight" && values.size() == 3) {
			values[0] = {};
			values[1] = {0.0f, 0.0f, -100000.0f, 0.0f};
			values[2] = {1.0f, 0.0f, 0.0f, 0.0f};
		}
	};
	const auto getTexture = [&](std::string_view name) -> void * {
		if (name == "BaseTexture") return RetailFX::nativeTexture(m_treeTexture);
		if (name == "ShroudTexture") return RetailFX::nativeTexture(shroud->getShroudTexture());
		if (name == "CloudTexture") return RetailFX::nativeTexture(TheTerrainRenderObject->peekCloudTexture());
		return nullptr;
	};
	static const bool captureDraw = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	static const bool traceEffects = std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS") != nullptr;
	auto *terrainScene = W3DLayerTerrainScene::Active();
	const bool layerDirect = terrainScene && camera && !captureDraw;
	bool drawn = layerDirect;
	if (!layerDirect)
		drawn = m_vegetationPass->drawVegetation(device, m_retailVertices[batch], m_retailIndices[batch], setBinding, getTexture);
	if (drawn)
	{
		DX8Wrapper::User_Pointer_Drawn("effect-vegetation", {User_Pointer_Span(m_retailVertices[batch])},
			{User_Pointer_Span(m_retailIndices[batch])});
		if (terrainScene && camera)
		{
			W3DLayerTerrainScene::ScopedCamera cameraScope(terrainScene, camera);
			float layerWorld[4][4] = {};
			float layerView[4][4] = {};
			float layerInvView[4][4] = {};
			float layerProjection[4][4] = {};
			float layerViewProjection[4][4] = {};
			W3DLayerTerrainScene::Camera_Effect_Matrices(*camera, layerWorld, layerView, layerInvView,
				layerProjection, layerViewProjection);
			const auto layerFog = W3DLayerTerrainScene::Fog_From_Scene(TheTerrainRenderObject->Get_Scene());
			const auto layerSetBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> values,
				std::span<int> bools) {
				if (values.empty())
					return;
				const auto &name = binding.name;
				if (name == "WorldViewProjection")
					W3DLayerTerrainScene::Write_Matrix_Registers(values, layerViewProjection);
				else if (name == "World")
					W3DLayerTerrainScene::Write_Matrix_Registers(values, layerWorld);
				else if (name == "ViewI")
					W3DLayerTerrainScene::Write_Matrix_Registers(values, layerInvView);
				else if (name == "Fog")
					std::copy_n(layerFog.begin(), std::min(layerFog.size(), values.size()), values.begin());
				else
					setBinding(binding, values, bools);
			};
			W3DLayerRetailVegetationTextures layerTextures;
			layerTextures.base = m_treeTexture;
			layerTextures.shroud = shroud->getShroudTexture();
			layerTextures.cloud = TheTerrainRenderObject->peekCloudTexture();
			if (terrainScene->Submit_Retail_Vegetation(m_retailVertices[batch], m_retailIndices[batch],
				layerSetBinding, layerTextures, batch, m_retailBufferRevision[batch],
				m_retailDirtyVertexBegin[batch], m_retailDirtyVertexEnd[batch]))
			{
				m_retailDirtyVertexBegin[batch] = 0;
				m_retailDirtyVertexEnd[batch] = 0;
			}
			else if (layerDirect)
				drawn = false;
		}
	}
	if (!m_tracedVegetation && traceEffects) {
		m_tracedVegetation = true;
		std::fprintf(stderr, "[RetailFX] %s Vegetation Default (%d atlas vertices)\n",
			drawn ? "Drew" : "Could not draw", m_curNumTreeVertices[batch]);
	}
	return drawn;
}

void W3DTreeBuffer::update(Real timeScale)
{
	if (TheScriptEngine)
	{
		const BreezeInfo& info = TheScriptEngine->getBreezeInfo();
		if (info.m_breezeVersion != m_curSwayVersion)
		{
			updateSway(info);
		}
	}
	for (Int i = 0; i < MAX_SWAY_TYPES; i++)
	{
		m_preparedSwayFactor[i].Set(0.0f, 0.0f, 0.0f);
		m_curSwayOffset[i] += m_curSwayStep[i] * timeScale;
		if (m_curSwayOffset[i] > NUM_SWAY_ENTRIES - 1)
		{
			m_curSwayOffset[i] -= NUM_SWAY_ENTRIES - 1;
		}
		Int minOffset = REAL_TO_INT_FLOOR(m_curSwayOffset[i]);
		if (minOffset >= 0 && minOffset + 1 < NUM_SWAY_ENTRIES)
		{
			Real f2 = m_curSwayOffset[i] - minOffset;
			Real f1 = 1.0f - f2;
			m_preparedSwayFactor[i] = f1 * m_swayOffsets[minOffset] + f2 * m_swayOffsets[minOffset + 1];
			m_preparedSwayFactor[i] *= m_curSwayFactor[i];
		}
	}

	for (Int curTree=0; curTree<m_numTrees; curTree++) {
		Int type = m_trees[curTree].treeType;
		if (type<0 || type>=m_numTreeTypes) {
			continue;
		}
		const W3DTreeDrawModuleData *moduleData = m_treeTypes[type].m_data;
		if (moduleData == nullptr) {
			continue;
		}
		if(m_trees[curTree].m_toppleState == TOPPLE_FALLING ||
			 m_trees[curTree].m_toppleState == TOPPLE_FOGGED) {
			updateTopplingTree(m_trees+curTree, ClientTime::timeScale(timeScale));
			m_anyPushChanged = true;
		} else if(m_trees[curTree].m_toppleState == TOPPLE_DOWN) {
			if (!BitIsSet(m_trees[curTree].m_options, W3D_TOPPLE_OPTIONS_EMPTIED) &&
					(moduleData->m_killWhenToppled || BitIsSet(m_trees[curTree].m_options, W3D_TOPPLE_OPTIONS_SINK))) {
				sinkTree(m_trees[curTree], *moduleData, timeScale);
			}
		} else if (m_trees[curTree].pushAsideDelta!=0.0f) {
			m_anyPushChanged = true;
			m_trees[curTree].pushAside += m_trees[curTree].pushAsideDelta * timeScale;
			if (m_trees[curTree].pushAside>=1.0f) {
				m_trees[curTree].pushAside = 1.0f;
				m_trees[curTree].pushAsideDelta = (moduleData->m_framesToMoveInward > 0) ? (-1.0f/(Real)moduleData->m_framesToMoveInward) : 0.0f;
			} else if (m_trees[curTree].pushAside<=0.0f) {
				m_trees[curTree].pushAsideDelta = 0.0f;
				m_trees[curTree].pushAside = 0.0f;
			}
		}
		if (BitIsSet(m_trees[curTree].m_options, W3D_TOPPLE_OPTIONS_EMPTIED)) {
			sinkTree(m_trees[curTree], *moduleData, timeScale);
		}
	}
}

//=============================================================================
// W3DTreeBuffer::drawTrees
//=============================================================================
/** Draws the trees.  Uses camera to cull. */
//=============================================================================
void W3DTreeBuffer::drawTrees(CameraClass * camera, RefRenderObjListIterator *pDynamicLightsIterator)
{
	RT_ACCESS_READ("Terrain.trees");
	USE_PERF_TIMER(Tree_Render)
	if (!m_isTerrainPass) {
		return;
	}
	const Bool showTrees = TheGlobalData->m_useTrees;

	m_isTerrainPass = false;

	const bool legacyShadows = showTrees && TheW3DProjectedShadowManager &&
		(TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes) &&
		(!TheRetailTerrainShadow || !TheRetailTerrainShadow->isReady());
	if (showTrees && m_treeTexture==nullptr) {
		if (legacyShadows) {
			Real stretchX, stretchY;
			if (treeShadowStretch(stretchX, stretchY)) {
				drawModelShadows(camera, stretchX, stretchY);
			}
		}
		return;
	}
	cull(camera, ShaderClass::Is_Backface_Culling_Inverted() ? 1 : 0);

	Int curTree;
	// Draw tree shadows.
	// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Trees use decal shadows even when volumetric shadows are enabled
	if (m_shadow && legacyShadows) {
		W3DLayerTerrainScene::ScopedCamera layerCamera(W3DLayerTerrainScene::Active(), camera);
		for (curTree=0; curTree<m_numTrees; curTree++) {
			Int type = m_trees[curTree].treeType;
			// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Bounds check type
			if (type<0 || type>=m_numTreeTypes) {
				// deleted.
				continue;
			}
			// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 With ShadowsForProps on, every tree gets a shadow decal even if type omitted DoShadow
			if (!m_trees[curTree].visible ||
				(!m_treeTypes[type].m_doShadow && (!TheGlobalData || !TheGlobalData->m_shadowsForProps))) {
				continue;
			}

			if (m_trees[curTree].m_toppleState == TOPPLE_FALLING ||
					m_trees[curTree].m_toppleState == TOPPLE_DOWN) {
				continue;
			}
			m_shadow->setSize(m_treeTypes[type].m_shadowSize, m_treeTypes[type].m_shadowSize);
			m_shadow->setPosition(m_trees[curTree].location.X, m_trees[curTree].location.Y, m_trees[curTree].location.Z);
			TheW3DProjectedShadowManager->queueDecal(m_shadow);
		}
		TheW3DProjectedShadowManager->flushDecals(m_shadow->getTexture(0), SHADOW_DECAL);
	}

	if (!showTrees)
		return;

	if (m_anythingChanged) {
		loadTreesInVertexAndIndexBuffers(pDynamicLightsIterator);
		m_anythingChanged = false;
	} else if (m_anyPushChanged) {
		m_anyPushChanged = false;
		RenderStats::add(RenderStats::instance().treePushUpdates);
		updateVertexBuffer();
	}

//#define DEBUG_TEXTURE 1
#ifdef DEBUG_TEXTURE // Draw the combined texture for debugging. jba. [4/21/2003]
	// Setup the vertex buffer, shader & texture.
	DX8Wrapper::Set_Shader(detailAlphaShader);
	DX8Wrapper::Set_Texture(0,m_treeTexture);
	DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8, 6);
	//draw an infinite sky plane
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8, DX8_FVF_XYZNDUV2, 4);
	{
		DynamicIBAccessClass::WriteLockClass ibLock(&ib_access);
		UnsignedShort *ndx = ibLock.Get_Index_Array();

		if (ndx) {
			ndx[0] = 0;
			ndx[1] = 1;
			ndx[2] = 2;
			ndx[3] = 1;
			ndx[4] = 3;
			ndx[5] = 2;
		}
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* verts=lock.Get_Formatted_Vertex_Array();
		if(verts)
		{
			Real width = 300;
			Real origin = 40;
			verts[0].x=origin;
			verts[0].y=origin;
			verts[0].z=15;
			verts[0].u1=0;
			verts[0].v1=0;
			verts[0].diffuse=0xffffffff;

			verts[1].x=origin+width;
			verts[1].y=origin;
			verts[1].z=15;
			verts[1].u1=1;
			verts[1].v1=0;
			verts[1].diffuse=0xffffffff;

			verts[2].x=origin;
			verts[2].y=origin+width;
			verts[2].z=15;
			verts[2].u1=0;
			verts[2].v1=1;
			verts[2].diffuse=0xffffffff;

			verts[3].x=origin+width;
			verts[3].y=origin+width;
			verts[3].z=15;
			verts[3].u1=1;
			verts[3].v1=1;
			verts[3].diffuse=0xffffffff;
		}
	}

	DX8Wrapper::Set_Index_Buffer(ib_access,0);
	DX8Wrapper::Set_Vertex_Buffer(vb_access);

	Matrix3D tm(1);
	DX8Wrapper::Set_Transform(D3DTS_WORLD,tm);

	DX8Wrapper::Draw_Triangles(	0,2, 0,	4);	//draw a quad, 2 triangles, 4 verts
#endif


	if (m_curNumTreeIndices[0] == 0) {
		return;
	}
	DX8Wrapper::Set_Shader(detailAlphaShader);

	DX8Wrapper::Set_Texture(0,m_treeTexture);
	DX8Wrapper::Set_Texture(1,nullptr);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXCOORDINDEX, 1);
	// Draw all the trees.
	DX8Wrapper::Apply_Render_State_Changes();
	const Bool mirrored = TheWaterRenderObj && TheWaterRenderObj->isRenderingMirror();
	const bool reflectFixedTrees = camera && mirrored && !m_dwTreeVertexShader && W3DLayerFrame::Is_Drawing_Reflection_World();
	Matrix4x4 reflectedView;
	if (reflectFixedTrees)
		reflectedView = Matrix4x4(camera->Get_View_Matrix()).Transpose();
	Matrix4x4 shroudTransform;
	const bool hasShroud = W3DShaderManager::setShroudTex(1,
		reflectFixedTrees ? &reflectedView : nullptr, reflectFixedTrees ? &shroudTransform : nullptr);
	DX8Wrapper::Apply_Render_State_Changes();

	if (m_dwTreeVertexShader) {
		// GeneralsX @bugfix BenderAI 13/02/2026 Matrix4x4 for GLM compatibility (fighter19 pattern)
		Matrix4x4 matProj, matView, matWorld;
		DX8Wrapper::_Get_DX8_Transform(D3DTS_WORLD, matWorld);
		DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, matView);
		DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, matProj);
		Matrix4x4 mat;
		D3DXMatrixMultiply( (D3DXMATRIX*)&mat, (D3DXMATRIX*)&matView, (D3DXMATRIX*)&matProj );
		D3DXMatrixMultiply( (D3DXMATRIX*)&mat, (D3DXMATRIX*)&matWorld, (D3DXMATRIX*)&mat );
		D3DXMatrixTranspose( (D3DXMATRIX*)&mat, (D3DXMATRIX*)&mat );

		// c4  - Composite World-View-Projection Matrix
		DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  4, &mat,  4 );
		Vector4 noSway(0,0,0,0);
		DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  8, &noSway,  1 );

		for (Int i = 0; i < MAX_SWAY_TYPES; i++) {
			Vector4 sway4(m_preparedSwayFactor[i].X, m_preparedSwayFactor[i].Y, m_preparedSwayFactor[i].Z, 0);
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  9+i, &sway4,  1 );
		}

		W3DShroud *shroud;
		if ((shroud=TheTerrainRenderObject->getShroud()) != nullptr) {
			// Setup shroud texture info [6/6/2003]
			float xoffset = 0;
			float yoffset = 0;
			Real width=shroud->getCellWidth();
			Real height=shroud->getCellHeight();

			xoffset = -(float)shroud->getDrawOriginX() + width;
			yoffset = -(float)shroud->getDrawOriginY() + height;
			Vector4 offset(xoffset, yoffset, 0, 0);
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  32, &offset,  1 );
			width = 1.0f/(width*shroud->getTextureWidth());
			height = 1.0f/(height*shroud->getTextureHeight());
			offset.Set(width, height, 1, 1);
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  33, &offset,  1 );

		} else {
			Vector4 offset(0,0,0,0);
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  32, &offset,  1 );
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShaderConstant(  33, &offset,  1 );
		}

		DX8Wrapper::Set_Vertex_Shader(m_dwTreeVertexShader);

	} else {
		DX8Wrapper::Set_Vertex_Shader(DX8_FVF_XYZNDUV1);
	}


	Int bNdx;
	for (bNdx=0;bNdx<MAX_BUFFERS; bNdx++) {
		if (m_curNumTreeIndices[bNdx]==0) {
			break;
		}
		if (drawRetailVegetation(bNdx, m_preparedSwayFactor, camera))
			continue;
		DX8Wrapper::Set_Index_Buffer(m_indexTree[bNdx],0);
		DX8Wrapper::Set_Vertex_Buffer(m_vertexTree[bNdx]);
		// Render the waving grass
		DX8Wrapper::Apply_Render_State_Changes();
		if (m_dwTreeVertexShader) {
			DX8Wrapper::_Get_D3D_Device8()->SetVertexShader(m_dwTreeVertexShader);
			DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(0,  D3DTSS_TEXCOORDINDEX, 0);
			DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(1,  D3DTSS_TEXCOORDINDEX, 1);
			DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(1,  D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		}
		else if (reflectFixedTrees)
		{
			const auto &vertices = m_reflectionVertices[bNdx];
			DX8Wrapper::Observe_Transient_Triangles(static_cast<unsigned>(vertices.size()),
				std::as_bytes(std::span(vertices)), m_retailIndices[bNdx], 1, hasShroud ? &shroudTransform : nullptr,
				&m_reflectionVertices[bNdx], m_retailBufferRevision[bNdx]);
		}
		DX8Wrapper::Draw_Triangles(	0, m_curNumTreeIndices[bNdx]/3, 0,	m_curNumTreeVertices[bNdx]);
	}

	DX8Wrapper::Set_Vertex_Shader(DX8_FVF_XYZNDUV1);
	DX8Wrapper::Set_Pixel_Shader(0);
	DX8Wrapper::Invalidate_Cached_Render_States();	//code above mucks around with W3D states so make sure we reset

	// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Draw object-tree model shadows
	if (legacyShadows) {
		Real stretchX, stretchY;
		if (treeShadowStretch(stretchX, stretchY)) {
			drawModelShadows(camera, stretchX, stretchY);
		}
	}

}

//-------------------------------------------------------------------------------------------------
///< Start the toppling process by giving a force vector
//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::applyTopplingForce( TTree *tree, const Coord3D* toppleDirection, Real toppleSpeed,
																			 UnsignedInt options )
{
	// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Null/bounds check tree and treeData
	if (!tree || tree->m_toppleState != TOPPLE_UPRIGHT) {
		return;
	}
	if (tree->treeType < 0 || tree->treeType >= m_numTreeTypes) {
		return;
	}
	const W3DTreeDrawModuleData* d = m_treeTypes[tree->treeType].m_data;
	if (d == nullptr) {
		return;
	}
  // Having a low toppleSpeed is BAD. In particular, if the toppleSpeed is exactly 0, the
  // tree will stay upright forever, frozen in place (because the sway update is dead)
  // but never dying
  if ( toppleSpeed < d->m_minimumToppleSpeed )
  {
    toppleSpeed = d->m_minimumToppleSpeed;
  }

	tree->m_toppleDirection = *toppleDirection;
	tree->m_toppleDirection.normalize();
	tree->m_angularAccumulation = 0;

	tree->m_angularVelocity = toppleSpeed * d->m_initialVelocityPercent;
	tree->m_angularAcceleration = toppleSpeed * d->m_initialAccelPercent;
	tree->m_toppleState = TOPPLE_FALLING;
	tree->m_options = options | (tree->m_options & W3D_TOPPLE_OPTIONS_EMPTIED);
	Coord3D pos;
	pos.set(tree->location.X, tree->location.Y, tree->location.Z);
	FXList::doFXPos(d->m_toppleFX, &pos);
	m_anyPushChanged = true;
	tree->m_mtx.Make_Identity();
	tree->m_mtx.Set_Translation(tree->location);

}

// this is our "bounce" limit -- slightly less that 90 degrees, to account for slop.
static const Real ANGULAR_LIMIT = PI/2 - PI/64;

//-------------------------------------------------------------------------------------------------
///< Keep track of rotational fall distance, bounce and/or stop when needed.
//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::updateTopplingTree(TTree *tree, Real timeScale)
{
	RT_ACCESS_WRITE("Terrain.trees");
	//DLOG(Debug::Format("updating W3DTreeBuffer %08lx\n",this));
	// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Null/bounds check tree and treeData
	if (!tree) return;
	DEBUG_ASSERTCRASH(tree->m_toppleState != TOPPLE_UPRIGHT, ("hmm, we should be sleeping here"));
	if ( (tree->m_toppleState == TOPPLE_UPRIGHT)  ||  (tree->m_toppleState == TOPPLE_DOWN) )
		return;

	if (tree->treeType < 0 || tree->treeType >= m_numTreeTypes) {
		return;
	}
	const W3DTreeDrawModuleData* d = m_treeTypes[tree->treeType].m_data;
	if (d == nullptr) {
		return;
	}
	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
	Coord3D pos;
	pos.set(tree->location.X, tree->location.Y, tree->location.Z);
	ObjectShroudStatus ss = ThePartitionManager->getPropShroudStatusForPlayer(localPlayerIndex, &pos);
	if (ss==OBJECTSHROUD_FOGGED) {
		// Don't update fogged trees. [8/11/2003]
		tree->m_toppleState = TOPPLE_FOGGED;
		return;
	} else if (tree->m_toppleState == TOPPLE_FOGGED) {
		// was fogged, now isn't.
		tree->m_angularVelocity = 0;
		tree->m_toppleState = TOPPLE_DOWN;
		tree->m_mtx.In_Place_Pre_Rotate_X(-ANGULAR_LIMIT * tree->m_toppleDirection.y);
		tree->m_mtx.In_Place_Pre_Rotate_Y(ANGULAR_LIMIT * tree->m_toppleDirection.x);
		if (d->m_killWhenToppled || BitIsSet(tree->m_options, W3D_TOPPLE_OPTIONS_SINK)) {
			// If got killed in the fog, just remove. jba [8/11/2003]
			tree->m_sinkFramesLeft = 0.0f;
		}
		return;
	}
	const Real VELOCITY_BOUNCE_LIMIT = 0.01f;				// if the velocity after a bounce will be this or lower, just stop at zero
	const Real VELOCITY_BOUNCE_SOUND_LIMIT = 0.03f;	// and if this low, then skip the bounce sound

	Real curVelToUse = tree->m_angularVelocity * timeScale;
	if (tree->m_angularAccumulation + curVelToUse > ANGULAR_LIMIT)
		curVelToUse = ANGULAR_LIMIT - tree->m_angularAccumulation;

	tree->m_mtx.In_Place_Pre_Rotate_X(-curVelToUse * tree->m_toppleDirection.y);
	tree->m_mtx.In_Place_Pre_Rotate_Y(curVelToUse * tree->m_toppleDirection.x);

	tree->m_angularAccumulation += curVelToUse;
	if ((tree->m_angularAccumulation >= ANGULAR_LIMIT) && (tree->m_angularVelocity > 0))
	{
		// Hit so either bounce or stop if too little remaining velocity.
		tree->m_angularVelocity *= -d->m_bounceVelocityPercent;

		if( BitIsSet( tree->m_options, W3D_TOPPLE_OPTIONS_NO_BOUNCE ) == TRUE ||
				fabs(tree->m_angularVelocity) < VELOCITY_BOUNCE_LIMIT )
		{
			// too slow, just stop
			tree->m_angularVelocity = 0;
			tree->m_toppleState = TOPPLE_DOWN;
			if (d->m_killWhenToppled || BitIsSet(tree->m_options, W3D_TOPPLE_OPTIONS_SINK)) {
				tree->m_sinkFramesLeft = d->m_sinkFrames;
			}
		}
		else if( fabs(tree->m_angularVelocity) >= VELOCITY_BOUNCE_SOUND_LIMIT )
		{
			// fast enough bounce to warrant the bounce fx
			if( BitIsSet( tree->m_options, W3D_TOPPLE_OPTIONS_NO_FX ) == FALSE ) {
				Vector3 loc(0, 0, 3*TREE_RADIUS_APPROX); // Kinda towards the top of the tree. jba. [7/11/2003]
				Vector3 xloc;
				tree->m_mtx.Transform_Vector(tree->m_mtx, loc, &xloc);
				Coord3D pos;
				pos.set(xloc.X, xloc.Y, xloc.Z);
				FXList::doFXPos(d->m_bounceFX, &pos);
			}
		}
	}
	else
	{
		tree->m_angularVelocity += tree->m_angularAcceleration * timeScale;
	}

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::crc( Xfer *xfer )
{
	// empty. jba [8/11/2003]
}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize sink frames as float instead of integer
	*/
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	Int i;
	Int numTrees = m_numTrees;
	xfer->xferInt(&numTrees);
	const Bool restoreLegacyCover = xfer->getXferMode() == XFER_LOAD &&
		TheTerrainLogic && TheTerrainLogic->hasLegacyMapTreesToRestore();
	std::vector<Coord3D> deletedTrees;
	if (xfer->getXferMode() == XFER_LOAD)	{
		m_numTrees = 0;
		m_updateAllKeys = true;
		m_anythingChanged = true;
		m_cullViewValid[0] = m_cullViewValid[1] = false;
		for (i=0; i<PARTITION_WIDTH_HEIGHT*PARTITION_WIDTH_HEIGHT; i++) {
			m_areaPartition[i] = END_OF_PARTITION;
		}
	}

	// Save trees. [8/11/2003]
	for	(i=0; i<numTrees; i++) {
		TTree tree;
		memset(&tree, 0, sizeof(tree));
		AsciiString modelName;
		AsciiString modelTexture;
		Int treeType = DELETED_TREE_TYPE;
		if (xfer->getXferMode() != XFER_LOAD) {
			tree = m_trees[i];
			treeType = m_trees[i].treeType;
			// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Bounds check treeType and null check m_data
			if (treeType >= 0 && treeType < m_numTreeTypes && m_treeTypes[treeType].m_data) {
				modelName = m_treeTypes[treeType].m_data->m_modelName;
				modelTexture = m_treeTypes[treeType].m_data->m_textureName;
			}
		}
		xfer->xferAsciiString(&modelName);
		xfer->xferAsciiString(&modelTexture);
		if (xfer->getXferMode() == XFER_LOAD) {
			Int j;
			for (j=0; j<m_numTreeTypes; j++) {
				if (m_treeTypes[j].m_data &&
						m_treeTypes[j].m_data->m_modelName.compareNoCase(modelName)==0 &&
						m_treeTypes[j].m_data->m_textureName.compareNoCase(modelTexture)==0) {
					treeType = j;
					break;
				}
			}
		}

		xfer->xferReal(&tree.location.X);
		xfer->xferReal(&tree.location.Y);
		xfer->xferReal(&tree.location.Z);
		if (restoreLegacyCover && modelName.isEmpty() && modelTexture.isEmpty())
			deletedTrees.push_back({tree.location.X, tree.location.Y, tree.location.Z});

		xfer->xferReal(&tree.scale);	///< Scale at location.
		xfer->xferReal(&tree.sin);	///< Sine of the rotation angle at location.
		xfer->xferReal(&tree.cos);	///< Cosine of the rotation angle at location.

		xfer->xferDrawableID(&tree.drawableID);	///< Drawable this tree corresponds to.

		// Topple parameters. [7/7/2003]
		xfer->xferReal(&tree.m_angularVelocity);	///< Velocity in degrees per frame (or is it radians per frame?)
		xfer->xferReal(&tree.m_angularAcceleration);	///< Acceleration angularVelocity is increasing
		xfer->xferCoord3D(&tree.m_toppleDirection);	///< Z-less direction we are toppling
		xfer->xferUser(&tree.m_toppleState, sizeof(tree.m_toppleState));	///< Stage this module is in.
		xfer->xferReal(&tree.m_angularAccumulation);	///< How much have I rotated so I know when to bounce.
		xfer->xferUnsignedInt(&tree.m_options);	///< topple options
		xfer->xferMatrix3D(&tree.m_mtx);

		if (version <= 1)
		{
			UnsignedInt sinkFramesLeft = (UnsignedInt)tree.m_sinkFramesLeft;
			xfer->xferUnsignedInt(&sinkFramesLeft);	///< Toppled trees sink into the terrain & disappear, how many frames left.
			tree.m_sinkFramesLeft = (Real)sinkFramesLeft;
		}
		else
		{
			xfer->xferReal(&tree.m_sinkFramesLeft);	///< Toppled trees sink into the terrain & disappear, how many frames left.
		}

		// GeneralsX @bugfix fbraz3 01/10/2026 Issue #347: Bounds check treeType and null check m_data
		if (xfer->getXferMode() == XFER_LOAD && treeType != DELETED_TREE_TYPE && treeType >= 0 && treeType < m_numTreeTypes && m_treeTypes[treeType].m_data) {
			Coord3D pos;
			pos.set(tree.location.X, tree.location.Y, tree.location.Z);
			const Bool added = addTree(tree.drawableID, pos, tree.scale, 0.0f, 0.0f, m_treeTypes[treeType].m_data);
			if (added) {
				TTree *curTree = &m_trees[m_numTrees-1];
				curTree->sin = tree.sin;
				curTree->cos = tree.cos;
				curTree->m_angularAccumulation = tree.m_angularAccumulation;
				curTree->m_angularAcceleration = tree.m_angularAcceleration;
				curTree->m_angularVelocity = tree.m_angularVelocity;
				curTree->m_toppleDirection = tree.m_toppleDirection;
				curTree->m_toppleState = tree.m_toppleState;
				curTree->m_options = tree.m_options;
				curTree->m_mtx = tree.m_mtx;
				curTree->m_sinkFramesLeft = tree.m_sinkFramesLeft;
			}
		}
	}

	if (restoreLegacyCover)
		TheTerrainLogic->restoreLegacyMapTrees(deletedTrees);
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::loadPostProcess()
{
	// empty. jba [8/11/2003]
}

// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Model shadow handover to tree buffer
//=============================================================================
// W3DTreeBuffer::addShadowTexture
//=============================================================================
/** Finds this texture in the shadow list, adding it if it is new. */
//=============================================================================
Int W3DTreeBuffer::addShadowTexture(TextureClass *tex)
{
	Int i;
	for (i=0; i<m_numShadowTextures; i++) {
		if (m_shadowTextures[i] == tex) {
			return i;
		}
	}
	if (m_numShadowTextures >= MAX_SHADOW_TEXTURES) {
		return -1;
	}
	m_shadowTextures[m_numShadowTextures] = nullptr;
	REF_PTR_SET(m_shadowTextures[m_numShadowTextures], tex);
	return m_numShadowTextures++;
}

//=============================================================================
// W3DTreeBuffer::addModelShadow
//=============================================================================
/** Takes over the shadow of a tree the map placed as a real object. */
//=============================================================================
Bool W3DTreeBuffer::addModelShadow(DrawableID id, RenderObjClass *robj)
{
	if (!m_initialized || robj == nullptr || m_numModelShadows >= MAX_MODEL_SHADOWS) {
		return false;
	}

	TModelShadow &ms = m_modelShadows[m_numModelShadows];
	ms.drawableID = id;
	ms.numMesh = 0;
	ms.visible = false;

	Int subCount = 1;
	Bool isHLod = robj->Class_ID() == RenderObjClass::CLASSID_HLOD;
	if (isHLod) {
		subCount = ((HLodClass *)robj)->Get_Lod_Model_Count(0);
	}

	Int i;
	for (i=0; i<subCount && ms.numMesh<4; i++) {
		RenderObjClass *sub = isHLod ? ((HLodClass *)robj)->Peek_Lod_Model(0, i) : robj;
		if (sub == nullptr || sub->Class_ID() != RenderObjClass::CLASSID_MESH) {
			continue;
		}
		MeshClass *mesh = (MeshClass *)sub;
		if (mesh->Peek_Model() == nullptr || mesh->Peek_Model()->Get_Flag(MeshGeometryClass::SKIN)) {
			continue;
		}
		if (mesh->Peek_Model()->Get_Vertex_Count() < 3) {
			continue;
		}

		TextureClass *tex = nullptr;
		MaterialInfoClass *matInfo = mesh->Get_Material_Info();
		if (matInfo) {
			if (matInfo->Texture_Count() > 0) {
				tex = matInfo->Peek_Texture(0);
			}
			REF_PTR_RELEASE(matInfo);
		}
		if (tex == nullptr) {
			continue;
		}
		Int texNdx = addShadowTexture(tex);
		if (texNdx < 0) {
			continue;
		}

		ms.mesh[ms.numMesh] = nullptr;
		REF_PTR_SET(ms.mesh[ms.numMesh], mesh);
		ms.texNdx[ms.numMesh] = texNdx;
		ms.numMesh++;
	}

	if (ms.numMesh == 0) {
		return false;
	}

	ms.baseZ = 0.0f;
	ms.visible = false;
	m_numModelShadows++;
	return true;
}

//=============================================================================
// W3DTreeBuffer::removeModelShadow
//=============================================================================
/** Forgets a model shadow. */
//=============================================================================
void W3DTreeBuffer::removeModelShadow(DrawableID id)
{
	Int i;
	for (i=0; i<m_numModelShadows; i++) {
		if (m_modelShadows[i].drawableID != id) {
			continue;
		}
		Int k;
		for (k=0; k<m_modelShadows[i].numMesh; k++) {
			REF_PTR_RELEASE(m_modelShadows[i].mesh[k]);
		}
		m_numModelShadows--;
		if (i != m_numModelShadows) {
			m_modelShadows[i] = m_modelShadows[m_numModelShadows];
		}
		m_modelShadows[m_numModelShadows].numMesh = 0;
		m_modelShadows[m_numModelShadows].drawableID = INVALID_DRAWABLE_ID;
		return;
	}
}

//=============================================================================
// W3DTreeBuffer::drawModelShadows
//=============================================================================
/** Lays the object trees' triangles on the ground. */
//=============================================================================
void W3DTreeBuffer::drawModelShadows(CameraClass *camera, Real stretchX, Real stretchY)
{
	DrawListLabelScope drawListLabel("terrain-tree-shadows");
	if (m_numModelShadows == 0 || m_numShadowTextures == 0) {
		return;
	}

	Int i, t;
	Int numVisible = 0;
	for (i=0; i<m_numModelShadows; i++) {
		TModelShadow &ms = m_modelShadows[i];
		ms.visible = false;
		ms.baseZ = 0.0f;
		Int k;
		for (k=0; k<ms.numMesh; k++) {
			const AABoxClass &box = ms.mesh[k]->Get_Bounding_Box();
			Real bottom = box.Center.Z - box.Extent.Z;
			if (k == 0 || bottom < ms.baseZ) {
				ms.baseZ = bottom;
			}
			if (!ms.visible && (camera == nullptr || !camera->Cull_Sphere(ms.mesh[k]->Get_Bounding_Sphere()))) {
				ms.visible = true;
			}
		}
		for (k=0; k<ms.numMesh && !ms.visible; k++) {
			ms.visible = shadowCanReachView(camera->Get_Frustum(), ms.mesh[k]->Get_Bounding_Sphere(), ms.baseZ,
				stretchX, stretchY);
		}
		if (ms.visible) {
			numVisible++;
		}
	}
	if (numVisible == 0) {
		return;
	}

	const UnsignedInt shadowDiffuse = (UnsignedInt)TREE_SHADOW_ALPHA << 24;

	VertexMaterialClass *vmat = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	DX8Wrapper::Set_Shader(modelShadowShader);
	DX8Wrapper::Set_Texture(1, nullptr);

	for (t=0; t<m_numShadowTextures; t++) {
		Int numVertex = 0;
		Int numIndex = 0;
		for (i=0; i<m_numModelShadows; i++) {
			if (!m_modelShadows[i].visible) {
				continue;
			}
			Int k;
			for (k=0; k<m_modelShadows[i].numMesh; k++) {
				if (m_modelShadows[i].texNdx[k] != t) {
					continue;
				}
				MeshModelClass *model = m_modelShadows[i].mesh[k]->Peek_Model();
				if (numVertex + model->Get_Vertex_Count() > MAX_SHADOW_BATCH_VERTEX) {
					continue;
				}
				numVertex += model->Get_Vertex_Count();
				numIndex += 3*model->Get_Polygon_Count();
			}
		}
		if (numVertex == 0 || numIndex == 0) {
			continue;
		}

		DynamicVBAccessClass vbAccess(BUFFER_TYPE_DYNAMIC_DX8, DX8_FVF_XYZNDUV2, numVertex);
		DynamicIBAccessClass ibAccess(BUFFER_TYPE_DYNAMIC_DX8, numIndex);
		{
			DynamicVBAccessClass::WriteLockClass vbLock(&vbAccess);
			DynamicIBAccessClass::WriteLockClass ibLock(&ibAccess);
			VertexFormatXYZNDUV2 *vb = vbLock.Get_Formatted_Vertex_Array();
			UnsignedShort *ib = ibLock.Get_Index_Array();
			if (vb == nullptr || ib == nullptr) {
				continue;
			}

			Int curVertex = 0;
			Int curIndex = 0;
			for (i=0; i<m_numModelShadows; i++) {
				if (!m_modelShadows[i].visible) {
					continue;
				}
				Int k;
				for (k=0; k<m_modelShadows[i].numMesh; k++) {
					if (m_modelShadows[i].texNdx[k] != t) {
						continue;
					}
					MeshModelClass *model = m_modelShadows[i].mesh[k]->Peek_Model();
					Int meshVerts = model->Get_Vertex_Count();
					Int meshPolys = model->Get_Polygon_Count();
					if (curVertex + meshVerts > numVertex || curIndex + 3*meshPolys > numIndex) {
						continue;
					}
					const Vector3 *pVert = model->Get_Vertex_Array();
					const Vector2 *uvs = model->Get_UV_Array_By_Index(0);
					const TriIndex *pPoly = model->Get_Polygon_Array();
					if (pVert == nullptr || uvs == nullptr || pPoly == nullptr) {
						continue;
					}
					const Matrix3D &xform = m_modelShadows[i].mesh[k]->Get_Transform();
					Real baseZ = m_modelShadows[i].baseZ;

					Int v;
					Int startVertex = curVertex;
					for (v=0; v<meshVerts; v++) {
						Vector3 world;
						Matrix3D::Transform_Vector(xform, pVert[v], &world);
						Real height = world.Z - baseZ;
						if (height < 0.0f) {
							height = 0.0f;
						}
						Real landX = world.X + height*stretchX;
						Real landY = world.Y + height*stretchY;
						Real groundZ = TheTerrainRenderObject != nullptr
														? TheTerrainRenderObject->getHeightMapHeight(landX, landY, nullptr)
														: baseZ;
						vb[curVertex].x = landX;
						vb[curVertex].y = landY;
						vb[curVertex].z = groundZ + TREE_SHADOW_LIFT;
						vb[curVertex].nx = 0.0f;
						vb[curVertex].ny = 0.0f;
						vb[curVertex].nz = 1.0f;
						vb[curVertex].diffuse = shadowDiffuse;
						vb[curVertex].u1 = uvs[v].U;
						vb[curVertex].v1 = uvs[v].V;
						vb[curVertex].u2 = 0.0f;
						vb[curVertex].v2 = 0.0f;
						curVertex++;
					}
					for (v=0; v<meshPolys; v++) {
						ib[curIndex++] = startVertex + pPoly[v].I;
						ib[curIndex++] = startVertex + pPoly[v].J;
						ib[curIndex++] = startVertex + pPoly[v].K;
					}
				}
			}
			numVertex = curVertex;
			numIndex = curIndex;
		}
		if (numIndex == 0) {
			continue;
		}

		DX8Wrapper::Set_Texture(0, m_shadowTextures[t]);
		DX8Wrapper::Set_Index_Buffer(ibAccess, 0);
		DX8Wrapper::Set_Vertex_Buffer(vbAccess);
		DX8Wrapper::Draw_Triangles(0, numIndex/3, 0, numVertex);
	}

	DX8Wrapper::Invalidate_Cached_Render_States();
}




