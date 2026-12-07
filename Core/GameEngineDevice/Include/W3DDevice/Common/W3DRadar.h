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

// FILE: W3DRadar.h ///////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, January 2002
// Desc:   W3D radar implementation, this has the necessary device dependent drawing
//				 necessary for the radar

///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/Radar.h"
#include "W3DDevice/Common/RadarLayer.h"
#include "WW3D2/ww3dformat.h"
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

class AptScene;
// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class TextureClass;
class SurfaceClass;
class TerrainLogic;

// PROTOTYPES /////////////////////////////////////////////////////////////////////////////////////
//-------------------------------------------------------------------------------------------------
/** W3D radar class.  This has the device specific implementation of the radar such as
	* the drawing routines */
//-------------------------------------------------------------------------------------------------
class W3DRadar : public Radar
{

public:

	W3DRadar();
	virtual ~W3DRadar() override;

	virtual void xfer( Xfer *xfer ) override;

	virtual void init() override;																		///< subsystem init
	virtual void update() override;																	///< subsystem update
	void prepareDraw() override;
	void uploadPreparedOverlay() override;
	virtual void reset() override;																		///< subsystem reset

	virtual void newMap( TerrainLogic *terrain ) override;				///< reset radar for new map

	virtual void draw( Int pixelX, Int pixelY, Int width, Int height ) override;		///< draw the radar

	virtual void clearShroud() override;
	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting) override; ///< set the shroud level at shroud cell x,y
	virtual void beginSetShroudLevel() override; ///< call this once before multiple calls to setShroudLevel for better performance
	virtual void endSetShroudLevel() override; ///< call this once after beginSetShroudLevel and setShroudLevel

	virtual void refreshTerrain( TerrainLogic *terrain ) override;
	virtual void refreshObjects() override;

	virtual void notifyViewChanged() override; ///< signals that the camera view has changed
	RetailFX::RadarLayer Layer_Image(TextureClass *texture) const;
	RetailFX::RadarLayerPixels &Layer_Pixels(RetailFX::RadarLayer layer);

private:
	void captureLayerPixels(RetailFX::RadarLayer layer, WW3DFormat format, const void *pixels, int pitch,
		int left, int top, int right, int bottom);
	std::array<RetailFX::RadarLayerPixels, static_cast<std::size_t>(RetailFX::RadarLayer::Count)> m_layerPixels;

protected:

	void drawSingleBeaconEvent( Int pixelX, Int pixelY, Int width, Int height, Int index );
	void drawSingleGenericEvent( Int pixelX, Int pixelY, Int width, Int height, Int index );
	void logNewRetailAlerts() const;
	Bool drawRetailAlert(Int pixelX, Int pixelY, Int width, Int height, const RadarEvent &event);
	void drawRetailPing(Int pixelX, Int pixelY, Int width, Int height, const Coord3D& position,
		const char* name, UnsignedInt elapsed, UnsignedInt duration);
	std::map<std::string, std::unique_ptr<AptScene>> m_retailPings;
	void loadMapRadarImage();

	void initializeTextureFormats();				///< find format to use for the radar texture
	void deleteResources();									///< delete resources used
	void drawEvents( Int pixelX, Int pixelY, Int width, Int height);		///< draw all of the radar events
	void drawHeroIcon( Int pixelX, Int pixelY, Int width, Int height, const Coord3D *pos );	//< draw a hero icon
	void drawViewBox( Int pixelX, Int pixelY, Int width, Int height );  ///< draw view box
	void buildTerrainTexture( TerrainLogic *terrain );	 ///< create the terrain texture of the radar
	void drawIcons( Int pixelX, Int pixelY, Int width, Int height );	///< draw all of the radar icons
	void buildOverlayStaging();
	void uploadOverlayStaging(TextureClass *texture);
	void ensureShroudStaging();
	void markShroudDirtyRect(Int minX, Int minY, Int maxX, Int maxY);
	void flushShroudStagingToPrepared();
	void uploadShroudStaging(TextureClass *texture);
	void updateShroudStatus();
	static Bool canRenderObject( const RadarObject *rObj, const Player *localPlayer );
	void renderObjectList( const RadarObject *listHead, void *bits, Int pitch, WW3DFormat format, UnsignedInt bytesPerPixel, Bool heroesOnly = FALSE );
	void interpolateColorForHeight( RGBColor *color,
																	Real height,
																	Real hiZ,
																	Real midZ,
																	Real loZ );		///< "shade" color according to height value
	void reconstructViewBox();							///< remake the view box
	void radarToPixel( const ICoord2D *radar, ICoord2D *pixel,
										 Int radarUpperLeftX, Int radarUpperLeftY,
										 Int radarWidth, Int radarHeight );  ///< convert radar coord to pixel location

	WW3DFormat m_terrainTextureFormat;						///< format to use for terrain texture
	Image *m_terrainImage;												///< terrain image abstraction for drawing
	Image *m_mapRadarImage = nullptr;
	TextureClass *m_terrainTexture;								///< terrain background texture

	WW3DFormat m_overlayTextureFormat;
	Image *m_overlayImage;
	TextureClass *m_overlayTexture;
	std::vector<UnsignedByte> m_overlayStagingPixels;
	Int m_overlayStagingPitch = 0;
	Bool m_overlayStagingDirty = FALSE;

	WW3DFormat m_shroudTextureFormat;							///< format to use for shroud texture
	Image *m_shroudImage;													///< shroud image abstraction for drawing
	TextureClass *m_shroudTexture;								///< shroud texture
	SurfaceClass *m_shroudSurface;								///< surface to shroud texture
	void *m_shroudSurfaceBits;										///< shroud surface bits
	int m_shroudSurfacePitch;											///< shroud surface pitch
	WW3DFormat m_shroudSurfaceFormat;							///< shroud surface format
	UnsignedInt m_shroudSurfacePixelSize;					///< shroud surface pixel size
	std::vector<UnsignedByte> m_shroudStagingPixels;
	Int m_shroudStagingPitch = 0;
	Bool m_shroudStagingDirty = FALSE;
	Int m_shroudDirtyMinX = 0;
	Int m_shroudDirtyMinY = 0;
	Int m_shroudDirtyMaxX = -1;
	Int m_shroudDirtyMaxY = -1;
	std::vector<UnsignedByte> m_preparedShroudPixels;
	Int m_preparedShroudPitch = 0;
	Bool m_preparedShroudDirty = FALSE;

	Int m_textureWidth;														///< width for all radar textures
	Int m_textureHeight;													///< height for all radar textures

	//
	// We want to keep a flag that tells us when to reconstruct the view box.
	// We want to avoid making the view box every frame because the 4 points
	// visible on the edge of the screen will "jitter" unevenly as we translate
	// real world coordinates to integer radar positions.
	//
	Bool m_reconstructViewBox;										///< true when we need to reconstruct the box
	ICoord2D m_viewBox[ 4 ];											///< radar cell points for the 4 corners of view box
};
