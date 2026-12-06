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

// FILE: W3DRadar.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, January 2002
// Desc:   W3D radar implementation, this has the necessary device dependent drawing
//				 necessary for the radar
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/Debug.h"
#include "Common/Errors.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RetailFileLayers.h"
#include "Common/ThingTemplate.h"

#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/StealthUpdate.h"

#include "GameClient/Color.h"
#include "GameClient/AptScene.h"
#include "GameClient/Module/RadarMarkerClientUpdate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/Line2D.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"
#include "GameLogic/PartitionManager.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/texture.h"
#include "WW3D2/dx8caps.h"
#include "WWMath/vector2i.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>


// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
enum { OVERLAY_REFRESH_RATE = 6 };  ///< over updates once this many frames

//-------------------------------------------------------------------------------------------------
/** Is the point legal, that is, inside the resolution of the radar cells */
//-------------------------------------------------------------------------------------------------
inline Bool legalRadarPoint( Int px, Int py )
{

	if( px < 0 || py < 0 || px >= RADAR_CELL_WIDTH || py >= RADAR_CELL_HEIGHT )
		return FALSE;

	return TRUE;

}

//-------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static WW3DFormat findFormat(const WW3DFormat formats[], WW3DFormat fallback = WW3D_FORMAT_X8R8G8B8)
{
	for( Int i = 0; formats[ i ] != WW3D_FORMAT_UNKNOWN; i++ )
	{

		if( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( formats[ i ] ) )
		{

			return formats[ i ];

		}

	}
	// GeneralsX @bugfix W3DRadar: When DXVK/MoltenVK caps query returns no supported
	// format (e.g. CheckDeviceFormat fails on macOS for R8G8B8/R5G6B5), fall back to 
	// the provided fallback which is guaranteed to be supported on any modern Vulkan-capable GPU. 
	// Without this, texture creation silently produces a null D3D texture and crashes later in buildTerrainTexture.
#if !defined(_WIN32)
	fprintf(stderr, "W3DRadar: findFormat: no supported format found in caps query - falling back to %d\n", fallback);
	fflush(stderr);
#endif
	DEBUG_CRASH(("WW3DRadar: No appropriate texture format") );
	return fallback;
}

//-------------------------------------------------------------------------------------------------
/** Find the texture format we're going to use for the radar.  The texture format must
	* be supported by the hardware.  The "more preferred" formats appear at the top of
	* the format tables in order from most preferred to least preferred */
//-------------------------------------------------------------------------------------------------
void W3DRadar::initializeTextureFormats()
{
	if (!DX8Wrapper::Get_Current_Caps())
	{
		fprintf(stderr, "ERROR: Cannot initialize radar without a graphics device\n");
		fflush(stderr);
		throw ERROR_INVALID_D3D;
	}

	const WW3DFormat terrainFormats[] =
	{
		WW3D_FORMAT_R8G8B8,
		WW3D_FORMAT_X8R8G8B8,
		WW3D_FORMAT_R5G6B5,
		WW3D_FORMAT_X1R5G5B5,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};
	const WW3DFormat overlayFormats[] =
	{
		WW3D_FORMAT_A8R8G8B8,
		WW3D_FORMAT_A4R4G4B4,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};
	const WW3DFormat shroudFormats[] =
	{
		WW3D_FORMAT_A8R8G8B8,
		WW3D_FORMAT_A4R4G4B4,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};

	// find a format for the terrain texture
	m_terrainTextureFormat = findFormat(terrainFormats, WW3D_FORMAT_X8R8G8B8);

	// find a format for the overlay texture
	m_overlayTextureFormat = findFormat(overlayFormats, WW3D_FORMAT_A8R8G8B8);

	// find a format for the shroud texture
	m_shroudTextureFormat = findFormat(shroudFormats, WW3D_FORMAT_A8R8G8B8);

}

//-------------------------------------------------------------------------------------------------
/** Delete resources used specifically in this W3D radar implementation */
//-------------------------------------------------------------------------------------------------
void W3DRadar::deleteResources()
{

	//
	// delete terrain resources used
	//
	if( m_terrainTexture )
		m_terrainTexture->Release_Ref();
	m_terrainTexture = nullptr;

	deleteInstance(m_terrainImage);
	m_terrainImage = nullptr;
	deleteInstance(m_mapRadarImage);
	m_mapRadarImage = nullptr;

	//
	// delete overlay resources used
	//
	if( m_overlayTexture )
		m_overlayTexture->Release_Ref();
	m_overlayTexture = nullptr;

	deleteInstance(m_overlayImage);
	m_overlayImage = nullptr;

	//
	// delete shroud resources used
	//
	if( m_shroudTexture )
		m_shroudTexture->Release_Ref();
	m_shroudTexture = nullptr;

	deleteInstance(m_shroudImage);
	m_shroudImage = nullptr;

	DEBUG_ASSERTCRASH(m_shroudSurface == nullptr, ("W3DRadar::deleteResources: m_shroudSurface is expected null"));
	DEBUG_ASSERTCRASH(m_shroudSurfaceBits == nullptr, ("W3DRadar::deleteResources: m_shroudSurfaceBits is expected null"));

}

//-------------------------------------------------------------------------------------------------
/** Reconstruct the view box given the current camera settings */
//-------------------------------------------------------------------------------------------------
void W3DRadar::reconstructViewBox()
{
	m_reconstructViewBox = FALSE;

	Coord3D world[ 4 ];
	ICoord2D radar[ 4 ];
	Int i;

	// Get the 4 points of the view corners in the 3D world at the average Z height in the map
	//
	//  1-------2
	//   \     /
	//    4---3
	if( TheTacticalView->getScreenCornerWorldPointsAtZ(&world[0], &world[1], &world[2], &world[3], getTerrainAverageZ()) == PlaneClass::NO_INTERSECTION )
		return;

	// convert each of the 4 points in the world to radar cell positions
	for( i = 0; i < 4; i++ )
	{

		// first convert to radar cells
 		radar[ i ].x = world[ i ].x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
 		radar[ i ].y = world[ i ].y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		//
		// store these points in the view box array which contains a first position
		// of (0,0) and then offsets for each additional entry point
		//
		if( i == 0 )
		{

			m_viewBox[ i ].x = 0;
			m_viewBox[ i ].y = 0;

		}
		else
		{

			m_viewBox[ i ].x = radar[ i ].x - radar[ i - 1 ].x;
			m_viewBox[ i ].y = radar[ i ].y - radar[ i - 1 ].y;

		}

	}

}

//-------------------------------------------------------------------------------------------------
/** Convert radar position to actual pixel coord */
//-------------------------------------------------------------------------------------------------
void W3DRadar::radarToPixel( const ICoord2D *radar, ICoord2D *pixel,
														 Int radarUpperLeftX, Int radarUpperLeftY,
														 Int radarWidth, Int radarHeight )
{

	// sanity
	if( radar == nullptr || pixel == nullptr )
		return;

	pixel->x = (radar->x * radarWidth / static_cast<float>(RADAR_CELL_WIDTH)) + radarUpperLeftX;
	// note the "inverted" y here to orient the way our world looks with +x=right and -y=down
	pixel->y = ((static_cast<float>(RADAR_CELL_HEIGHT) - 1 - radar->y) * radarHeight / static_cast<float>(RADAR_CELL_HEIGHT)) + radarUpperLeftY;

}


//-------------------------------------------------------------------------------------------------
/** Draw a hero icon at a position, given radar box upper left location and dimensions.  */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawHeroIcon( Int pixelX, Int pixelY, Int width, Int height, const Coord3D *pos )
{
	// get the hero icon image
	static const Image *image = (Image *)TheMappedImageCollection->findImageByName("HeroReticle");
	if (image != nullptr)
	{
		// convert world to radar coords
		ICoord2D ulRadar;
		ulRadar.x = pos->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
		ulRadar.y = pos->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		// convert radar to screen coords
		ICoord2D offsetScreen;
		radarToPixel( &ulRadar, &offsetScreen, pixelX, pixelY, width, height );

		// shift from an upper left to a center focus for the icon
		int iconWidth = image->getImageWidth();
		int iconHeight = image->getImageHeight();
		offsetScreen.x -= (iconWidth / 2) - 1;
		offsetScreen.y -= iconHeight / 2;

		// draw the icon
		TheDisplay->drawImage( image, offsetScreen.x , offsetScreen.y, offsetScreen.x + iconWidth, offsetScreen.y + iconHeight );
	}
}

//-------------------------------------------------------------------------------------------------
/** Draw a "box" into the texture passed in that represents the viewable area for
	* the tactical display into the game world */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawViewBox( Int pixelX, Int pixelY, Int width, Int height )
{
	ICoord2D ulScreen;
	ICoord2D ulRadar;
	Coord3D ulWorld;
	ICoord2D ulPixel;
	ICoord2D pixelStart, pixelEnd;
	ICoord2D clipStart, clipEnd;
	Real lineWidth = 1.0f;
	Color topColor = GameMakeColor( 225, 225, 0, 255 );
	Color bottomColor = GameMakeColor( 158, 158, 0, 255 );
	const Bool retail = RetailFileLayers::enabled();

	//
	// setup the clipping region ... note that this clipping region is not over just the
	// radar image area ... it's in the WHOLE window available for the radar
	//
	IRegion2D clipRegion;
	ICoord2D radarWindowSize, radarWindowScreenPos;
	GameWindow *radarWindow = getRadarWindow();
	if( radarWindow == nullptr )
		return;
	radarWindow->winGetSize( &radarWindowSize.x, &radarWindowSize.y );
	radarWindow->winGetScreenPosition( &radarWindowScreenPos.x, &radarWindowScreenPos.y );
	clipRegion.lo.x = radarWindowScreenPos.x;
	clipRegion.lo.y = radarWindowScreenPos.y;
	clipRegion.hi.x = radarWindowScreenPos.x + radarWindowSize.x;
	clipRegion.hi.y = radarWindowScreenPos.y + radarWindowSize.y;
	const auto drawEdge = [&](Color first, Color last)
	{
		if (!ClipLine2D(&pixelStart, &pixelEnd, &clipStart, &clipEnd, &clipRegion))
			return;
		if (retail)
			TheDisplay->drawLine(clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, 2.0f, GameMakeColor(255, 225, 64, 255));
		else if (first == last)
			TheDisplay->drawLine(clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, lineWidth, first);
		else
			TheDisplay->drawLine(clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, lineWidth, first, last);
	};

	// convert top left of screen into world position
	TheTacticalView->getOrigin( &ulScreen.x, &ulScreen.y );
	if( TheTacticalView->screenToWorldAtZ( &ulScreen, &ulWorld, getTerrainAverageZ() ) == PlaneClass::NO_INTERSECTION )
		return;

	// convert world to radar coords
 	ulRadar.x = ulWorld.x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
 	ulRadar.y = ulWorld.y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

	//
	// convert radar point to actual pixel coords on the screen, shifted
	// into position on the radar for where the radar is drawn and the size of the
	// area that the radar is drawn in
	//
	radarToPixel( &ulRadar, &ulPixel, pixelX, pixelY, width, height );

	//
	// using our view box offset array, convert each of those radar cell offset points
	// into screen pixels and draw the box.  The view box array is setup with the
	// first index containing (0,0) (the point we just converted in theory), with cell
	// offsets to each of the other corners in the following order
	// (upper left, upper right, lower right, lower left)
	//
	ICoord2D radar;

	// top line
	pixelStart = ulPixel;
	radar.x = ulRadar.x + m_viewBox[ 1 ].x;
	radar.y = ulRadar.y + m_viewBox[ 1 ].y;
	radarToPixel( &radar, &pixelEnd, pixelX, pixelY, width, height );
	drawEdge(topColor, topColor);

  // right line
	pixelStart = pixelEnd;
	radar.x += m_viewBox[ 2 ].x;
	radar.y += m_viewBox[ 2 ].y;
	radarToPixel( &radar, &pixelEnd, pixelX, pixelY, width, height );
	drawEdge(topColor, bottomColor);

  // bottom line
	pixelStart = pixelEnd;
	radar.x += m_viewBox[ 3 ].x;
	radar.y += m_viewBox[ 3 ].y;
	radarToPixel( &radar, &pixelEnd, pixelX, pixelY, width, height );
	drawEdge(bottomColor, bottomColor);

  // left line
	pixelStart = pixelEnd;
	pixelEnd = ulPixel;
	drawEdge(bottomColor, topColor);

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::drawSingleBeaconEvent( Int pixelX, Int pixelY, Int width, Int height, Int index )
{
	RadarEvent *event = &(m_event[index]);
	ICoord2D tri[ 3 ];
	ICoord2D start, end;
	Real angle, addAngle;
	Color startColor, endColor;
	Real lineWidth = 1.0f;
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	UnsignedInt frameDiff;							// frames the event has been alive for
	Real maxEventSize = width / 10.0f;   // max size of the event marker
	Int minEventSize = 6;     // min size of the event marker
	Int eventSize;									 // current size of a marker to draw
	const Real TIME_FROM_FULL_SIZE_TO_SMALL_SIZE = static_cast<float>(LOGICFRAMES_PER_SECOND) * 1.5;
	Real totalAnglesToSpin = 2.0f * PI;  ///< spin around this many angles going from big to small
	UnsignedByte r, g, b, a;

	// setup screen clipping region
	IRegion2D clipRegion;
	clipRegion.lo.x = pixelX;
	clipRegion.lo.y = pixelY;
	clipRegion.hi.x = pixelX + width;
	clipRegion.hi.y = pixelY + height;

	// get the difference in frame from the current frame to the frame we were created on
	frameDiff = currentFrame - event->createFrame;

	// compute the size of the event marker, it is largest when it starts and smallest at the end
	eventSize = REAL_TO_INT( maxEventSize * ( 1.0f - frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE) );

	// we never let the event size get too small
	if( eventSize < minEventSize )
		eventSize = minEventSize;

	// compute how much "angle" we will add to each point to make it rotate as it's getting small
	addAngle = -totalAnglesToSpin * (frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE);

	// create a triangle around the event
	angle = 0.0f - addAngle;
	tri[ 0 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 0 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	angle = 2.0f * PI / 3.0f - addAngle;
	tri[ 1 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 1 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	angle = -2.0f * PI / 3.0f - addAngle;
	tri[ 2 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 2 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	// translate radar coords to screen coords
	radarToPixel( &tri[ 0 ], &tri[ 0 ], pixelX, pixelY, width, height );
	radarToPixel( &tri[ 1 ], &tri[ 1 ], pixelX, pixelY, width, height );
	radarToPixel( &tri[ 2 ], &tri[ 2 ], pixelX, pixelY, width, height );

	//
	// make the colors we're going to use, when we're at our smallest size we will start to
	// fade the alpha away to transparent so that at our lifetime frame we are completely gone
	//

	// color 1 ------------------
	r = event->color1.red;
	g = event->color1.green;
	b = event->color1.blue;
	a = event->color1.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	startColor = GameMakeColor( r, g, b, a );

	// color 2 ------------------
	r = event->color2.red;
	g = event->color2.green;
	b = event->color2.blue;
	a = event->color2.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	endColor = GameMakeColor( r, g, b, a );

	// draw the lines
	if( ClipLine2D( &tri[ 0 ], &tri[ 1 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
	if( ClipLine2D( &tri[ 1 ], &tri[ 2 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
	if( ClipLine2D( &tri[ 2 ], &tri[ 0 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::drawSingleGenericEvent( Int pixelX, Int pixelY, Int width, Int height, Int index )
{
	RadarEvent *event = &(m_event[index]);
	ICoord2D tri[ 3 ];
	ICoord2D start, end;
	Real angle, addAngle;
	Color startColor, endColor;
	Real lineWidth = 1.0f;
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	UnsignedInt frameDiff;							// frames the event has been alive for
	Real maxEventSize = width / 2.0f;   // max size of the event marker
	Int minEventSize = 6;     // min size of the event marker
	Int eventSize;									 // current size of a marker to draw
	const Real TIME_FROM_FULL_SIZE_TO_SMALL_SIZE = static_cast<float>(LOGICFRAMES_PER_SECOND) * 1.5;
	Real totalAnglesToSpin = 2.0f * PI;  ///< spin around this many angles going from big to small
	UnsignedByte r, g, b, a;

	// setup screen clipping region
	IRegion2D clipRegion;
	clipRegion.lo.x = pixelX;
	clipRegion.lo.y = pixelY;
	clipRegion.hi.x = pixelX + width;
	clipRegion.hi.y = pixelY + height;

	// get the difference in frame from the current frame to the frame we were created on
	frameDiff = currentFrame - event->createFrame;

	// compute the size of the event marker, it is largest when it starts and smallest at the end
	eventSize = REAL_TO_INT( maxEventSize * ( 1.0f - frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE) );

	// we never let the event size get too small
	if( eventSize < minEventSize )
		eventSize = minEventSize;

	// compute how much "angle" we will add to each point to make it rotate as it's getting small
	addAngle = totalAnglesToSpin * (frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE);

	// create a triangle around the event
	angle = 0.0f - addAngle;
	tri[ 0 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 0 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	angle = 2.0f * PI / 3.0f - addAngle;
	tri[ 1 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 1 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	angle = -2.0f * PI / 3.0f - addAngle;
	tri[ 2 ].x = REAL_TO_INT( (DOUBLE_TO_REAL( Cos( angle ) ) * eventSize) + event->radarLoc.x );
	tri[ 2 ].y = REAL_TO_INT( (DOUBLE_TO_REAL( Sin( angle ) ) * eventSize) + event->radarLoc.y );

	// translate radar coords to screen coords
	radarToPixel( &tri[ 0 ], &tri[ 0 ], pixelX, pixelY, width, height );
	radarToPixel( &tri[ 1 ], &tri[ 1 ], pixelX, pixelY, width, height );
	radarToPixel( &tri[ 2 ], &tri[ 2 ], pixelX, pixelY, width, height );

	//
	// make the colors we're going to use, when we're at our smallest size we will start to
	// fade the alpha away to transparent so that at our lifetime frame we are completely gone
	//

	// color 1 ------------------
	r = event->color1.red;
	g = event->color1.green;
	b = event->color1.blue;
	a = event->color1.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	startColor = GameMakeColor( r, g, b, a );

	// color 2 ------------------
	r = event->color2.red;
	g = event->color2.green;
	b = event->color2.blue;
	a = event->color2.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	endColor = GameMakeColor( r, g, b, a );

	// draw the lines
	if( ClipLine2D( &tri[ 0 ], &tri[ 1 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
	if( ClipLine2D( &tri[ 1 ], &tri[ 2 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
	if( ClipLine2D( &tri[ 2 ], &tri[ 0 ], &start, &end, &clipRegion ) )
		TheDisplay->drawLine( start.x, start.y, end.x, end.y, lineWidth, startColor, endColor );
}

//-------------------------------------------------------------------------------------------------
/** Draw all the radar events */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawEvents( Int pixelX, Int pixelY, Int width, Int height )
{
	Int i;

	for( i = 0;  i < MAX_RADAR_EVENTS; i++ )
	{

		// only 'active' events actually have something to draw
		if( m_event[ i ].active == TRUE && m_event[ i ].type != RADAR_EVENT_FAKE )
		{

			const Bool retailDraw = drawRetailAlert(pixelX, pixelY, width, height, m_event[i]);
			if (retailDraw)
				continue;
			if (m_event[i].type == RADAR_EVENT_BEACON_PULSE)
				drawSingleBeaconEvent(pixelX, pixelY, width, height, i);
			else
				drawSingleGenericEvent(pixelX, pixelY, width, height, i);

		}

	}

}


static const char *retailAlertExport(RadarEventType type)
{
	switch (type)
	{
		case RADAR_EVENT_UNDER_ATTACK: return "PingAttack";
		case RADAR_EVENT_RETAIL_INFORMATION: return "PingInformation";
		case RADAR_EVENT_BEACON_PULSE: return "PingBeacon";
		case RADAR_EVENT_UPGRADE: return "PingUpgrade";
		case RADAR_EVENT_CONSTRUCTION: return "PingGeneric";
		default: return nullptr;
	}
}

void W3DRadar::logNewRetailAlerts() const
{
	static const Bool enabled = std::getenv("GENERALSX_RETAIL_RADAR_LOG") != nullptr;
	if (!enabled || !RetailFileLayers::enabled() || !rts::localPlayerHasRadar())
		return;

	const UnsignedInt now = TheGameLogic->getFrame();
	for (Int i = 0; i < MAX_RADAR_EVENTS; i++)
	{
		const RadarEvent &event = m_event[i];
		const char *name = retailAlertExport(event.type);
		if (!event.active || event.soundPlayed || !name || now < event.createFrame || now >= event.dieFrame)
			continue;
		std::fprintf(stderr, "RADAR ping frame=%u created=%u type=%d export=%s world=%.1f,%.1f lifetime=%u layer=event\n",
			now, event.createFrame, static_cast<Int>(event.type), name, event.worldLoc.x, event.worldLoc.y,
			event.dieFrame - event.createFrame);
		std::fflush(stderr);
	}
}

Bool W3DRadar::drawRetailAlert(Int pixelX, Int pixelY, Int width, Int height, const RadarEvent &event)
{
	if (!RetailFileLayers::enabled())
		return FALSE;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < event.createFrame || now >= event.dieFrame)
		return TRUE;

	const char *name = retailAlertExport(event.type);
	if (!name)
		return TRUE;

	drawRetailPing(pixelX, pixelY, width, height, event.worldLoc, name, now - event.createFrame,
		event.dieFrame - event.createFrame);
	return TRUE;
}

void W3DRadar::drawRetailPing(Int pixelX, Int pixelY, Int width, Int height, const Coord3D& position,
	const char* name, UnsignedInt elapsed, UnsignedInt duration)
{
	auto &scene = m_retailPings[name];
	if (!scene)
		scene = std::make_unique<AptScene>("Palantir", AptScene::AnimatedExport{name});
	const Int frames = scene->frameCount();
	if (frames == 0)
		return;

	const Int frame = duration ? static_cast<Int>(static_cast<uint64_t>(frames) * elapsed / duration) : elapsed % frames;
	ICoord2D radar;
	if (!worldToRadar(&position, &radar))
		return;
	ICoord2D center;
	radarToPixel(&radar, &center, pixelX, pixelY, width, height);
	const Real scale = scene->yScale();
	scene->drawFrameAt(frame, center.x, center.y, scale * (4.0f / 3.0f), scale);
}

//-------------------------------------------------------------------------------------------------
/** Draw all the radar icons */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawIcons( Int pixelX, Int pixelY, Int width, Int height )
{
	Player *player = rts::getObservedOrLocalPlayer();
	for (RadarObject *heroObj = m_localObjectList; heroObj; heroObj = heroObj->friend_getNext())
	{
		const Object *obj = heroObj->friend_getObject();

		if (!obj->isHero())
			continue;

		if (!canRenderObject(heroObj, player))
			continue;

		drawHeroIcon(pixelX, pixelY, width, height, obj->getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::updateShroudStatus()
{
	const Int playerIndex = rts::getObservedOrLocalPlayer()->getPlayerIndex();
	for (RadarObject *list : { m_objectList, m_localObjectList })
		for (RadarObject *rObj = list; rObj; rObj = rObj->friend_getNext())
			rObj->updateShroudStatus(playerIndex);
}

void W3DRadar::prepareDraw()
{
	if (!rts::localPlayerHasRadar())
		return;
	if (!RetailFileLayers::enabled() || TheGameClient->getFrame() % OVERLAY_REFRESH_RATE == 0)
		updateShroudStatus();
}

RetailFX::RadarLayer W3DRadar::Layer_Image(TextureClass *texture) const
{
	using RetailFX::RadarLayer;
	if (texture == m_terrainTexture)
		return RadarLayer::Terrain;
	if (texture == m_overlayTexture)
		return RadarLayer::Objects;
	if (texture == m_shroudTexture)
		return RadarLayer::Shroud;
	return RadarLayer::Count;
}

RetailFX::RadarLayerPixels &W3DRadar::Layer_Pixels(RetailFX::RadarLayer layer)
{
	return m_layerPixels[static_cast<std::size_t>(layer)];
}

void W3DRadar::captureLayerPixels(RetailFX::RadarLayer layer, WW3DFormat format, const void *pixels, int pitch,
	int left, int top, int right, int bottom)
{
	static const bool enabled = [] {
		const char *ui = std::getenv("GENERALSX_TEST_LAYER_UI");
		const char *mesh = std::getenv("GENERALSX_TEST_LAYER_LIVE_MESH");
		const bool uiOff = ui && std::strcmp(ui, "0") == 0;
		const bool meshOn = !mesh || std::strcmp(mesh, "0") != 0;
		return !uiOff && ((ui && std::strcmp(ui, "1") == 0) || meshOn || DX8Wrapper::Live_Fixed_Enabled());
	}();
	if (!enabled || !TheGlobalData || TheGlobalData->m_renderBackend == RENDER_BACKEND_DEFAULT)
		return;

	using Render::LegacyFormat;
	LegacyFormat packed;
	switch (format)
	{
	case WW3D_FORMAT_A8R8G8B8: packed = LegacyFormat::A8R8G8B8; break;
	case WW3D_FORMAT_X8R8G8B8: packed = LegacyFormat::X8R8G8B8; break;
	case WW3D_FORMAT_R8G8B8: packed = LegacyFormat::R8G8B8; break;
	case WW3D_FORMAT_R5G6B5: packed = LegacyFormat::R5G6B5; break;
	case WW3D_FORMAT_X1R5G5B5: packed = LegacyFormat::X1R5G5B5; break;
	case WW3D_FORMAT_A4R4G4B4: packed = LegacyFormat::A4R4G4B4; break;
	default: return;
	}
	left = std::max(left, 0);
	top = std::max(top, 0);
	right = std::min(right, m_textureWidth - 1);
	bottom = std::min(bottom, m_textureHeight - 1);
	if (right < left || bottom < top)
		return;
	const auto bytes = Render::Source_Bytes_Per_Element(packed);
	const auto rowPitch = std::uint32_t(m_textureWidth) * bytes;
	if (pixels && (pitch < 0 || std::uint32_t(pitch) < rowPitch))
		return;
	auto &snapshot = Layer_Pixels(layer);
	if (snapshot.format != packed || snapshot.width != unsigned(m_textureWidth) || snapshot.height != unsigned(m_textureHeight))
	{
		snapshot.format = packed;
		snapshot.width = m_textureWidth;
		snapshot.height = m_textureHeight;
		snapshot.pitch = rowPitch;
		snapshot.pixels.assign(std::size_t(rowPitch) * snapshot.height, 0);
		snapshot.dirty.Reset({Render::TextureKind::Texture2D, snapshot.width, snapshot.height});
		snapshot.dirty.Mark_All();
	}
	const auto columns = std::uint32_t(right - left + 1);
	const auto rows = std::uint32_t(bottom - top + 1);
	auto *destination = snapshot.pixels.data() + std::size_t(top) * rowPitch + left * bytes;
	for (std::uint32_t row = 0; row < rows; ++row)
	{
		if (pixels)
		{
			const auto *source = static_cast<const std::uint8_t *>(pixels) + std::size_t(top + row) * pitch + left * bytes;
			std::memcpy(destination, source, columns * bytes);
		}
		else
			std::memset(destination, 0, columns * bytes);
		destination += rowPitch;
	}
	snapshot.dirty.Mark_Rect(0, left, top, columns, rows);
}

void W3DRadar::updateObjectTexture(TextureClass *texture)
{
	// reset the overlay texture
	SurfaceClass *surface = texture->Get_Surface_Level();
	surface->Clear();
	captureLayerPixels(RetailFX::RadarLayer::Objects, m_overlayTextureFormat, nullptr, 0,
		0, 0, m_textureWidth - 1, m_textureHeight - 1);
	REF_PTR_RELEASE(surface);

	// rebuild the object overlay
	renderObjectList( m_objectList, texture );
	renderObjectList( m_localObjectList, texture );
	if (RetailFileLayers::enabled())
	{
		renderObjectList(m_objectList, texture, TRUE);
		renderObjectList(m_localObjectList, texture, TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool W3DRadar::canRenderObject( const RadarObject *rObj, const Player *localPlayer )
{
	if (rObj->isTemporarilyHidden())
	{
		return false;
	}

	const Object *obj = rObj->friend_getObject();

	//
	// check for shrouded status
	// if object is fogged or shrouded, don't render it
	//
	if (rObj->getShroudStatus() > OBJECTSHROUD_PARTIAL_CLEAR)
	{
		return false;
	}

	//
	// objects with a local only unit priority will only appear on the radar if they
	// are controlled by the local player, or if the local player is an observer (cause
	// they are godlike and can see everything)
	//
	if (obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY &&
		obj->getControllingPlayer() != localPlayer &&
		localPlayer->isPlayerActive() )
	{
		return false;
	}

	//
	// ML-- What the heck is this? local-only and neutral-observer-viewed units are stealthy?? Since when?
	// Now it twinkles for any stealthed object, whether locally controlled or neutral-observer-viewed
	//
	if (TheControlBar->getCurrentlyViewedPlayerRelationship(obj->getTeam()) == ENEMIES &&
		obj->testStatus( OBJECT_STATUS_STEALTHED ) &&
		!obj->testStatus( OBJECT_STATUS_DETECTED ) &&
		!obj->testStatus( OBJECT_STATUS_DISGUISED ) )
	{
		return false;
	}

	return true;
}

//-------------------------------------------------------------------------------------------------
/** Render an object list into the texture passed in */
//-------------------------------------------------------------------------------------------------
namespace
{
Color readOverlayPixel(const void* pixel, unsigned bytesPerPixel)
{
	Color color = 0;
	std::memcpy(&color, pixel, bytesPerPixel);
	if (bytesPerPixel == sizeof(UnsignedShort))
		return GameMakeColor(((color >> 8) & 15) * 17, ((color >> 4) & 15) * 17,
			(color & 15) * 17, (color >> 12) * 17);
	return color;
}

template <Int HalfSize>
void drawHeroMask(SurfaceClass& surface, WW3DFormat format, unsigned bytesPerPixel, void* bits, Int pitch,
	const ICoord2D& center, Color color, const UnsignedByte (&mask)[HalfSize][HalfSize])
{
	UnsignedByte red, green, blue, alpha;
	GameGetColorComponents(color, &red, &green, &blue, &alpha);
	for (Int y = 0; y < HalfSize * 2; ++y)
	{
		const Int py = center.y - HalfSize + y;
		const Int maskY = std::min(y, HalfSize * 2 - 1 - y);
		for (Int x = 0; x < HalfSize * 2; ++x)
		{
			const Int px = center.x - HalfSize + x;
			const Int maskX = std::min(x, HalfSize * 2 - 1 - x);
			const Int opacity = alpha * mask[maskY][maskX] / 255;
			if (opacity == 0 || !legalRadarPoint(px, py))
				continue;

			const auto* pixel = static_cast<const UnsignedByte*>(bits) + py * pitch + px * bytesPerPixel;
			UnsignedByte oldRed, oldGreen, oldBlue, oldAlpha;
			GameGetColorComponents(readOverlayPixel(pixel, bytesPerPixel), &oldRed, &oldGreen, &oldBlue, &oldAlpha);
			Color blended = GameMakeColor(red, green, blue, opacity);
			if (oldAlpha != 0 && opacity != 255)
			{
				const auto blend = [oldAlpha, opacity](Int oldComponent, Int component)
				{
					return (oldComponent * oldAlpha + component * opacity) / (oldAlpha + opacity);
				};
				blended = GameMakeColor(blend(oldRed, red), blend(oldGreen, green), blend(oldBlue, blue),
					255 - (255 - oldAlpha) * (255 - opacity) / 255);
			}
			surface.Draw_Pixel(px, py, ARGB_Color_To_WW3D_Color(format, blended), bytesPerPixel, bits, pitch);
		}
	}
}
}

void W3DRadar::renderObjectList( const RadarObject *listHead, TextureClass *texture, Bool heroesOnly )
{

	// sanity
	if( listHead == nullptr || texture == nullptr )
		return;

	// get surface for texture to render into
	SurfaceClass *surface = texture->Get_Surface_Level();

	// loop through all objects and draw
	ICoord2D radarPoint;

	Player *player = rts::getObservedOrLocalPlayer();

	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description(surfaceDesc);
	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);
	const Bool retail = RetailFileLayers::enabled();
	const Bool logMarks = heroesOnly && std::getenv("GENERALSX_RETAIL_RADAR_LOG");

	for( const RadarObject *rObj = listHead; rObj; rObj = rObj->friend_getNext() )
	{
		const Object *obj = rObj->friend_getObject();
		StealthUpdate* stealth = retail ? obj->getStealth() : nullptr;
		const ThingTemplate* disguise = stealth ? stealth->getDisguisedTemplate() : nullptr;
		if (retail)
		{
			const ThingTemplate* radarTemplate = disguise && obj->getControllingPlayer() != player
				? disguise : obj->getTemplate();
			if (radarTemplate->isKindOf(KINDOF_HERO) != heroesOnly)
				continue;
		}
		if (!canRenderObject(rObj, player))
			continue;

		// get object position
		const Coord3D *pos = obj->getPosition();

		// compute object position as a radar blip
		radarPoint.x = pos->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
		radarPoint.y = pos->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		// get the color we're going to draw in
		Color argbColor = rObj->getColor();

		if (heroesOnly)
		{
			constexpr UnsignedByte halo[][3] = {{3, 36, 69}, {36, 79, 79}, {69, 79, 79}};
			constexpr UnsignedByte core[][2] = {{0, 74}, {74, 255}};
			UnsignedByte red, green, blue, alpha;
			GameGetColorComponents(argbColor, &red, &green, &blue, &alpha);
			const UnsignedInt frame = TheGameLogic->getFrame();
			if (!disguise && obj->testStatus(OBJECT_STATUS_STEALTHED))
			{
				constexpr UnsignedInt period = 2 * LOGICFRAMES_PER_SECOND;
				const UnsignedInt phase = frame % period;
				alpha = 64 + (255 - 64) * std::min(phase, period - phase) / LOGICFRAMES_PER_SECOND;
				argbColor = GameMakeColor(red, green, blue, alpha);
			}
			const auto brighten = [](Int component) { return component + (255 - component) / 2; };
			drawHeroMask(*surface, surfaceDesc.Format, bytesPerPixel, pBits, pitch, radarPoint, argbColor, halo);
			drawHeroMask(*surface, surfaceDesc.Format, bytesPerPixel, pBits, pitch, radarPoint,
				GameMakeColor(brighten(red), brighten(green), brighten(blue), alpha), core);
			if (logMarks)
			{
				std::fprintf(stderr, "RADAR hero frame=%u object=%u cell=%d,%d rgba=%u,%u,%u,%u halo=6 core=4 layer=overlay\n",
					frame, static_cast<unsigned>(obj->getID()), radarPoint.x, radarPoint.y,
					red, green, blue, alpha);
				std::fflush(stderr);
			}
			continue;
		}

		// adjust the alpha for stealth units so they "fade/blink" on the radar for the controller
		// if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY )
		// ML-- What the heck is this? local-only and neutral-observer-viewed units are stealthy?? Since when?
		// Now it twinkles for any stealthed object, whether locally controlled or neutral-observer-viewed
		if( obj->testStatus( OBJECT_STATUS_STEALTHED ) )
		{
			UnsignedByte r, g, b, a;
			GameGetColorComponents( argbColor, &r, &g, &b, &a );

			const UnsignedInt framesForTransition = LOGICFRAMES_PER_SECOND;
			const UnsignedByte minAlpha = 32;

			Real alphaScale = INT_TO_REAL(TheGameLogic->getFrame() % framesForTransition) / (framesForTransition / 2.0f);
			if( alphaScale > 0.0f )
				a = REAL_TO_UNSIGNEDBYTE( ((alphaScale - 1.0f) * (255.0f - minAlpha)) + minAlpha );
			else
				a = REAL_TO_UNSIGNEDBYTE( (alphaScale * (255.0f - minAlpha)) + minAlpha );
			argbColor = GameMakeColor( r, g, b, a );

		}

		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);

		// draw the blip, but make sure the points are legal
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.y++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.x++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.y--;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

	}

	if (pBits)
		captureLayerPixels(RetailFX::RadarLayer::Objects, surfaceDesc.Format, pBits, pitch,
			0, 0, m_textureWidth - 1, m_textureHeight - 1);
	surface->Unlock();
	REF_PTR_RELEASE(surface);

}

//-------------------------------------------------------------------------------------------------
/** Shade the color passed in using the height parameter to lighten and darken it.  Colors
	* will be interpolated using the value "height" across the range from loZ to hiZ.  The
	* midZ is the "middle" point, height values above it will be lightened, while
	* lower ones are darkened. */
//-------------------------------------------------------------------------------------------------
void W3DRadar::interpolateColorForHeight( RGBColor *color,
																					Real height,
																					Real hiZ,
																					Real midZ,
																					Real loZ )
{
	const Real howBright = 0.95f;  // bigger is brighter (0.0 to 1.0)
	const Real howDark   = 0.60f;  // bigger is darker (0.0 to 1.0)

	// sanity on map height (flat maps bomb)
	if (hiZ == midZ)
		hiZ = midZ+0.1f;
	if (midZ == loZ)
		loZ = midZ-0.1f;
	if (hiZ == loZ)
		hiZ = loZ+0.2f;

	Real t;
	RGBColor colorTarget;

	// if "over" the middle height, interpolate lighter
	if( height >= midZ )
	{

		// how far are we from the middleZ towards the hi Z
		t = (height - midZ) / (hiZ - midZ);

		// compute what our "lightest" color possible we want to use is
		colorTarget.red = color->red + (1.0f - color->red) * howBright;
		colorTarget.green = color->green + (1.0f - color->green) * howBright;
		colorTarget.blue = color->blue + (1.0f - color->blue) * howBright;

	}
	else  // interpolate darker
	{

		// how far are we from the middleZ towards the low Z
		t = (midZ - height) / (midZ - loZ);

		// compute what the "darkest" color possible we want to use is
		colorTarget.red = color->red + (0.0f - color->red) * howDark;
		colorTarget.green = color->green + (0.0f - color->green) * howDark;
		colorTarget.blue = color->blue + (0.0f - color->blue) * howDark;

	}

	// interpolate toward the target color
	color->red = color->red + (colorTarget.red - color->red) * t;
	color->green = color->green + (colorTarget.green - color->green) * t;
	color->blue = color->blue + (colorTarget.blue - color->blue) * t;

	// keep the color real
	if( color->red < 0.0f )
		color->red = 0.0f;
	if( color->red > 1.0f )
		color->red = 1.0f;
	if( color->green < 0.0f )
		color->green = 0.0f;
	if( color->green > 1.0f )
		color->green = 1.0f;
	if( color->blue < 0.0f )
		color->blue = 0.0f;
	if( color->blue > 1.0f )
		color->blue = 1.0f;

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC METHODS /////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DRadar::W3DRadar()
{

	m_terrainTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_terrainImage = nullptr;
	m_terrainTexture = nullptr;

	m_overlayTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_overlayImage = nullptr;
	m_overlayTexture = nullptr;

	m_shroudTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_shroudImage = nullptr;
	m_shroudTexture = nullptr;
	m_shroudSurface = nullptr;
	m_shroudSurfaceBits = nullptr;
	m_shroudSurfacePitch = 0;
	m_shroudSurfaceFormat = WW3D_FORMAT_UNKNOWN;
	m_shroudSurfacePixelSize = 0;

	m_textureWidth = RADAR_CELL_WIDTH;
	m_textureHeight = RADAR_CELL_HEIGHT;

	m_reconstructViewBox = TRUE;

	for( Int i = 0; i < 4; i++ )
	{
		m_viewBox[ i ].zero();
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DRadar::~W3DRadar()
{

	// delete resources used for the W3D radar
	deleteResources();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::xfer( Xfer *xfer )
{
	Radar::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
/** Radar initialization */
//-------------------------------------------------------------------------------------------------
void W3DRadar::init()
{
	ICoord2D size;
	Region2D uv;

	// extending functionality
	Radar::init();

	// gather specific texture format information
	initializeTextureFormats();

	// allocate our terrain texture
	// poolify
	m_terrainTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_terrainTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_terrainTexture, ("W3DRadar: Unable to allocate terrain texture") );

	// allocate our overlay texture
	m_overlayTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_overlayTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_overlayTexture, ("W3DRadar: Unable to allocate overlay texture") );

	// set filter type for the overlay texture, try it and see if you like it, I don't ;)
//	m_overlayTexture->Set_Min_Filter( TextureFilterClass::FILTER_TYPE_NONE );
//	m_overlayTexture->Set_Mag_Filter( TextureFilterClass::FILTER_TYPE_NONE );

	// allocate our shroud texture
	m_shroudTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_shroudTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_shroudTexture, ("W3DRadar: Unable to allocate shroud texture") );
	m_shroudTexture->Get_Filter().Set_Min_Filter( TextureFilterClass::FILTER_TYPE_DEFAULT );
	m_shroudTexture->Get_Filter().Set_Mag_Filter( TextureFilterClass::FILTER_TYPE_DEFAULT );

	//
	// create images used for rendering and set them up with the textures
	//

	//
	// the terrain image, note the UV coords change it from (0,0) in the upper left
	// to (0,0) in the lower left cause that's how we are initially oriented in the
	// world (positive X to the right and positive Y up)
	//
	m_terrainImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_terrainImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_terrainImage->setRawTextureData( m_terrainTexture );
	m_terrainImage->setUV( &uv );
	m_terrainImage->setTextureWidth( m_textureWidth );
	m_terrainImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_terrainImage->setImageSize( &size );

	// the overlay image
	m_overlayImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_overlayImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_overlayImage->setRawTextureData( m_overlayTexture );
	m_overlayImage->setUV( &uv );
	m_overlayImage->setTextureWidth( m_textureWidth );
	m_overlayImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_overlayImage->setImageSize( &size );

	// the shroud image
	m_shroudImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_shroudImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_shroudImage->setRawTextureData( m_shroudTexture );
	m_shroudImage->setUV( &uv );
	m_shroudImage->setTextureWidth( m_textureWidth );
	m_shroudImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_shroudImage->setImageSize( &size );

}

//-------------------------------------------------------------------------------------------------
/** Reset the radar to the initial empty state ready for new data */
//-------------------------------------------------------------------------------------------------
void W3DRadar::reset()
{

	// extending functionality, call base class
	Radar::reset();
	deleteInstance(m_mapRadarImage);
	m_mapRadarImage = nullptr;

	// clear our texture data, but do not delete the resources
	SurfaceClass *surface;

	surface = m_terrainTexture->Get_Surface_Level();
	if( surface )
	{
		surface->Clear();
		captureLayerPixels(RetailFX::RadarLayer::Terrain, m_terrainTextureFormat, nullptr, 0,
			0, 0, m_textureWidth - 1, m_textureHeight - 1);
		REF_PTR_RELEASE(surface);
	}

	surface = m_overlayTexture->Get_Surface_Level();
	if( surface )
	{
		surface->Clear();
		captureLayerPixels(RetailFX::RadarLayer::Objects, m_overlayTextureFormat, nullptr, 0,
			0, 0, m_textureWidth - 1, m_textureHeight - 1);
		REF_PTR_RELEASE(surface);
	}

	// don't call Clear(); that wips to transparent. do this instead.
	//gs Dude, it's called CLEARshroud.  It needs to clear the shroud.
	clearShroud();

}

//-------------------------------------------------------------------------------------------------
/** Update */
//-------------------------------------------------------------------------------------------------
void W3DRadar::update()
{

	logNewRetailAlerts();
	Radar::update();

}

//-------------------------------------------------------------------------------------------------
/** Reset the radar for the new map data being given to it */
//-------------------------------------------------------------------------------------------------
void W3DRadar::newMap( TerrainLogic *terrain )
{

	//
	// extending functionality, call the base class ... this will cause a reset of the
	// system which will clear out our textures but not free them
	//
	Radar::newMap( terrain );

	// sanity
	if( terrain == nullptr )
		return;

	loadMapRadarImage();
	if (m_mapRadarImage)
		m_reconstructViewBox = TRUE;
	else
		buildTerrainTexture(terrain);

}

void W3DRadar::loadMapRadarImage()
{
	if (!RetailFileLayers::enabled())
		return;
	AsciiString base = TheGlobalData->m_mapName;
	if (!base.endsWithNoCase(".map"))
		return;
	base.truncateBy(4);
	for (const char *suffix : {"_art.tga", ".tga"})
	{
		AsciiString filename = base;
		filename.concat(suffix);
		if (!TheFileSystem->doesFileExist(filename.str()))
			continue;

		Image *image = newInstance(Image);
		image->setFilename(filename);
		Region2D uv = {{0.0f, 0.0f}, {1.0f, 1.0f}};
		image->setUV(&uv);
		if (TheDisplay->hasImageTexture(image))
		{
			m_mapRadarImage = image;
			return;
		}
		deleteInstance(image);
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::buildTerrainTexture( TerrainLogic *terrain )
{
	SurfaceClass *surface;
	RGBColor waterColor;

	// we will want to reconstruct our new view box now
	m_reconstructViewBox = TRUE;

	// setup our water color
	waterColor.red = TheWaterTransparency->m_radarColor.red;
	waterColor.green = TheWaterTransparency->m_radarColor.green;
	waterColor.blue = TheWaterTransparency->m_radarColor.blue;

	// get the terrain surface to draw in
	surface = m_terrainTexture->Get_Surface_Level();
	DEBUG_ASSERTCRASH( surface, ("W3DRadar: Can't get surface for terrain texture") );
	// GeneralsX @bugfix BenderAI 24/02/2026 W3DRadar: Guard against null surface level — can occur
	// when terrain texture creation silently fails (e.g. DXVK format fallback still not supported).
	// Without this guard the code dereferences a null pointer and crashes at surfaceDesc offset 0x18.
	if( !surface )
	{
#if !defined(_WIN32)
		fprintf(stderr, "W3DRadar: buildTerrainTexture: null surface level — terrain texture unavailable, skipping terrain build\n");
		fflush(stderr);
#endif
		return;
	}

	// build the terrain
	RGBColor sampleColor;
	RGBColor color;
	Int i, j, samples;
	Int x, y;
	ICoord2D radarPoint;
	Coord3D worldPoint;
	Bridge *bridge;

	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description(surfaceDesc);
	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);

	for( y = 0; y < m_textureHeight; y++ )
	{

		for( x = 0; x < m_textureWidth; x++ )
		{

			// what point are we inspecting
			radarPoint.x = x;
			radarPoint.y = y;
			radarToWorld2D( &radarPoint, &worldPoint );

			// check to see if this point is part of a working bridge
			Bool workingBridge = FALSE;
			bridge = TheTerrainLogic->findBridgeAt( &worldPoint );
			if( bridge != nullptr )
			{
				Object *obj = TheGameLogic->findObjectByID( bridge->peekBridgeInfo()->bridgeObjectID );

				if( obj )
				{
					BodyModuleInterface *body = obj->getBodyModule();

					if( body->getDamageState() != BODY_RUBBLE )
						workingBridge = TRUE;

				}

			}

			// create a color based on the Z height of the map
			Real waterZ;
			if( workingBridge == FALSE && terrain->isUnderwater( worldPoint.x, worldPoint.y, &waterZ ) )
			{
				const Int waterSamplesAway = 1;		// how many "tiles" from the center tile we will sample away
																					// to average a color for the tile color

				sampleColor.red = sampleColor.green = sampleColor.blue = 0.0f;
				samples = 0;

				for( j = y - waterSamplesAway; j <= y + waterSamplesAway; j++ )
				{

					if( j >= 0 && j < m_textureHeight )
					{

						for( i = x - waterSamplesAway; i <= x + waterSamplesAway; i++ )
						{

							if( i >= 0 && i < m_textureWidth )
							{

								// the the world point we are concerned with
								radarPoint.x = i;
								radarPoint.y = j;
								radarToWorld2D( &radarPoint, &worldPoint );

								// get color for this Z and add to our sample color
								Real underwaterZ;
								if( terrain->isUnderwater( worldPoint.x, worldPoint.y, nullptr, &underwaterZ ) )
								{
									// this is our "color" for water
									color = waterColor;

									// interpolate the water color for height in the water table
									interpolateColorForHeight( &color, underwaterZ, waterZ,
																						 waterZ,
																						 m_mapExtent.lo.z );

									// add color to our samples
									sampleColor.red += color.red;
									sampleColor.green += color.green;
									sampleColor.blue += color.blue;
									samples++;

								}

							}

						}

					}

				}

				// prevent divide by zeros
				if( samples == 0 )
					samples = 1;

				// set the color to an average of the colors read
				color.red = sampleColor.red / (Real)samples;
				color.green = sampleColor.green / (Real)samples;
				color.blue = sampleColor.blue / (Real)samples;

			}
			else  // regular terrain ...
			{
				const Int samplesAway = 1;  // how many "tiles" from the center tile we will sample away
																		// to average a color for the tile color

				sampleColor.red = sampleColor.green = sampleColor.blue = 0.0f;
				samples = 0;

				for( j = y - samplesAway; j <= y + samplesAway; j++ )
				{

					if( j >= 0 && j < m_textureHeight )
					{

						for( i = x - samplesAway; i <= x + samplesAway; i++ )
						{

							if( i >= 0 && i < m_textureWidth )
							{

								// the the world point we are concerned with
								radarPoint.x = i;
								radarPoint.y = j;
								radarToWorld( &radarPoint, &worldPoint );

								// get the color we're going to use here
								if( workingBridge )
								{
									AsciiString bridgeTName = bridge->getBridgeTemplateName();
									TerrainRoadType *bridgeTemplate = TheTerrainRoads->findBridge( bridgeTName );

									// sanity
									DEBUG_ASSERTCRASH( bridgeTemplate, ("W3DRadar::buildTerrainTexture - Can't find bridge template for '%s'", bridgeTName.str()) );

									// use bridge color
									if ( bridgeTemplate )
										color = bridgeTemplate->getRadarColor();
									else
										color.setFromInt(0xffffffff);
									//
									// we won't use the height of the terrain at this sample point, we will
									// instead use the height for the entire bridge
									//
									Real bridgeHeight = (bridge->peekBridgeInfo()->fromLeft.z +
																			 bridge->peekBridgeInfo()->fromRight.z +
																			 bridge->peekBridgeInfo()->toLeft.z +
																			 bridge->peekBridgeInfo()->toRight.z) / 4.0f;

									// interpolate the color, but use the bridge height, not the terrain height
									interpolateColorForHeight( &color, bridgeHeight,
																						 getTerrainAverageZ(),
																						 m_mapExtent.hi.z, m_mapExtent.lo.z );

								}
								else
								{

									// get the color at this point
									TheTerrainVisual->getTerrainColorAt( worldPoint.x, worldPoint.y, &color );

									// interpolate the color for height
									interpolateColorForHeight( &color, worldPoint.z, getTerrainAverageZ(),
																						 m_mapExtent.hi.z, m_mapExtent.lo.z );

								}

								// add color to our samples
								sampleColor.red += color.red;
								sampleColor.green += color.green;
								sampleColor.blue += color.blue;
								samples++;

							}

						}

					}

				}

				// prevent divide by zeros
				if( samples == 0 )
					samples = 1;

				// set the color to an average of the colors read
				color.red = sampleColor.red / (Real)samples;
				color.green = sampleColor.green / (Real)samples;
				color.blue = sampleColor.blue / (Real)samples;

			}

			// draw the pixel for the terrain at this point, note that because of the orientation
			// of our world we draw it with positive y in the "up" direction
			const Color argbColor = GameMakeColor( color.red * 255, color.green * 255, color.blue * 255, 255 );
			const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);
			surface->Draw_Pixel( x, y, pixelColor, bytesPerPixel, pBits, pitch );

		}

	}

	// all done with the surface
	if (pBits)
		captureLayerPixels(RetailFX::RadarLayer::Terrain, surfaceDesc.Format, pBits, pitch,
			0, 0, m_textureWidth - 1, m_textureHeight - 1);
	surface->Unlock();
	REF_PTR_RELEASE(surface);

}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::clearShroud()
{
#if ENABLE_CONFIGURABLE_SHROUD
	if (!TheGlobalData->m_shroudOn)
		return;
#endif

	// GeneralsX @bugfix felipebraz 10/06/2025 Defensive null check: on macOS/DXVK the underlying
	// D3D texture creation may fail silently (DX8_ErrorCode is a no-op in non-debug builds), leaving
	// Get_Surface_Level() returning nullptr. reset() already does this for the other textures.
	if (!m_shroudTexture)
		return;

	SurfaceClass *surface = m_shroudTexture->Get_Surface_Level();
	if (!surface)
		return;

	// fill to clear, shroud will make black.  Don't want to make something black that logic can't clear

	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();
	const Color color = RetailFileLayers::enabled() ? GameMakeColor(255, 255, 255, 255) :
		GameMakeColor(0, 0, 0, 0);

	for( Int y = 0; y < m_textureHeight; y++ )
	{
		surface->Draw_H_Line(y, 0, m_textureWidth-1, color, bytesPerPixel, pBits, pitch);
	}

	if (pBits)
		captureLayerPixels(RetailFX::RadarLayer::Shroud, m_shroudTextureFormat, pBits, pitch,
			0, 0, m_textureWidth - 1, m_textureHeight - 1);
	surface->Unlock();
	REF_PTR_RELEASE(surface);
}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::setShroudLevel(Int shroudX, Int shroudY, CellShroudStatus setting)
{
#if ENABLE_CONFIGURABLE_SHROUD
	if (!TheGlobalData->m_shroudOn)
		return;
#endif

	W3DShroud* shroud = TheTerrainRenderObject ? TheTerrainRenderObject->getShroud() : nullptr;
	if (!shroud)
		return;

	Int mapMinX = shroudX * shroud->getCellWidth();
	Int mapMinY = shroudY * shroud->getCellHeight();
	Int mapMaxX = (shroudX+1) * shroud->getCellWidth();
	Int mapMaxY = (shroudY+1) * shroud->getCellHeight();

	ICoord2D radarPoint;
	Coord3D worldPoint;

	worldPoint.x = mapMinX;
	worldPoint.y = mapMinY;
	worldToRadar( &worldPoint, &radarPoint );
	const Int radarMinX = radarPoint.x;
	const Int radarMinY = radarPoint.y;

	worldPoint.x = mapMaxX;
	worldPoint.y = mapMaxY;
	worldToRadar( &worldPoint, &radarPoint );
	const Int radarMaxX = radarPoint.x;
	const Int radarMaxY = radarPoint.y;

	// Int radarMinX = REAL_TO_INT_FLOOR(mapMinX / getXSample());
	// Int radarMinY = REAL_TO_INT_FLOOR(mapMinY / getYSample());
	// Int radarMaxX = REAL_TO_INT_CEIL(mapMaxX / getXSample());
	// Int radarMaxY = REAL_TO_INT_CEIL(mapMaxY / getYSample());

	/// @todo srj -- this really needs to smooth the display!

	//Logic is saying shroud.  We can add alpha levels here in client if needed.
	// W3DShroud is a 0-255 alpha byte.  Logic shroud is a double reference count.
	Int alpha;
	if( setting == CELLSHROUD_SHROUDED )
		alpha = 255;
	else if( setting == CELLSHROUD_FOGGED )
		alpha = 127;///< @todo placeholder to get feedback on logic work while graphic side being decided
	else
		alpha = 0;

	Color argbColor = GameMakeColor(0, 0, 0, alpha);
	if (RetailFileLayers::enabled())
	{
		const Int light = setting == CELLSHROUD_SHROUDED ? TheGlobalData->m_shroudAlpha :
			setting == CELLSHROUD_FOGGED ? TheGlobalData->m_fogAlpha : TheGlobalData->m_clearAlpha;
		const RGBColor tint = setting == CELLSHROUD_SHROUDED || setting == CELLSHROUD_FOGGED ?
			TheGlobalData->m_shroudColor : RGBColor{1.0f, 1.0f, 1.0f};
		argbColor = GameMakeColor(REAL_TO_INT(tint.red * light), REAL_TO_INT(tint.green * light),
			REAL_TO_INT(tint.blue * light), 255);
	}

	if (m_shroudSurface == nullptr)
	{
		// This is expensive.
		SurfaceClass* surface = m_shroudTexture->Get_Surface_Level();
		DEBUG_ASSERTCRASH( surface, ("W3DRadar: Can't get surface for Shroud texture") );
		SurfaceClass::SurfaceDescription surfaceDesc;
		surface->Get_Description(surfaceDesc);
		int pitch;
		void *pBits = surface->Lock(&pitch);
		const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);
		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);

		for( Int y = radarMinY; y <= radarMaxY; ++y )
		{
			for( Int x = radarMinX; x <= radarMaxX; ++x )
			{
				surface->Draw_Pixel( x, y, pixelColor, bytesPerPixel, pBits, pitch );
			}
		}

		if (pBits)
			captureLayerPixels(RetailFX::RadarLayer::Shroud, surfaceDesc.Format, pBits, pitch,
				radarMinX, radarMinY, radarMaxX, radarMaxY);
		surface->Unlock();
		REF_PTR_RELEASE(surface);
	}
	else
	{
		// This is cheap.
		DEBUG_ASSERTCRASH(m_shroudSurfaceBits != nullptr, ("W3DRadar::setShroudLevel: m_shroudSurfaceBits is not expected null"));
		DEBUG_ASSERTCRASH(m_shroudSurfaceFormat != WW3D_FORMAT_UNKNOWN, ("W3DRadar::setShroudLevel: m_shroudSurfaceFormat is not expected UNKNOWN"));
		DEBUG_ASSERTCRASH(m_shroudSurfacePixelSize != 0, ("W3DRadar::setShroudLevel: m_shroudSurfacePixelSize is not expected 0"));
		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(m_shroudSurfaceFormat, argbColor);

		for( Int y = radarMinY; y <= radarMaxY; ++y )
		{
			for( Int x = radarMinX; x <= radarMaxX; ++x )
			{
				m_shroudSurface->Draw_Pixel( x, y, pixelColor, m_shroudSurfacePixelSize, m_shroudSurfaceBits, m_shroudSurfacePitch );
			}
		}
		if (m_shroudSurfaceBits)
			captureLayerPixels(RetailFX::RadarLayer::Shroud, m_shroudSurfaceFormat, m_shroudSurfaceBits, m_shroudSurfacePitch,
				radarMinX, radarMinY, radarMaxX, radarMaxY);
	}
}

void W3DRadar::beginSetShroudLevel()
{
	DEBUG_ASSERTCRASH( m_shroudSurface == nullptr, ("W3DRadar::beginSetShroudLevel: m_shroudSurface is expected null") );
	m_shroudSurface = m_shroudTexture->Get_Surface_Level();
	DEBUG_ASSERTCRASH( m_shroudSurface != nullptr, ("W3DRadar::beginSetShroudLevel: Can't get surface for Shroud texture") );

	SurfaceClass::SurfaceDescription surfaceDesc;
	m_shroudSurface->Get_Description(surfaceDesc);
	m_shroudSurfaceBits = m_shroudSurface->Lock(&m_shroudSurfacePitch);
	m_shroudSurfaceFormat = surfaceDesc.Format;
	m_shroudSurfacePixelSize = Get_Bytes_Per_Pixel(surfaceDesc.Format);
}

void W3DRadar::endSetShroudLevel()
{
	DEBUG_ASSERTCRASH( m_shroudSurface != nullptr, ("W3DRadar::endSetShroudLevel: m_shroudSurface is not expected null") );
	if (m_shroudSurfaceBits != nullptr)
	{
		m_shroudSurface->Unlock();
		m_shroudSurfaceBits = nullptr;
		m_shroudSurfacePitch = 0;
		m_shroudSurfaceFormat = WW3D_FORMAT_UNKNOWN;
		m_shroudSurfacePixelSize = 0;
	}
	REF_PTR_RELEASE(m_shroudSurface);
}

//-------------------------------------------------------------------------------------------------
/** Actually draw the radar at the screen coordinates provided
	* NOTE about how drawing works: The radar images are computed at samples across the
	* map and are built into a "square" texture area.  At the time of drawing and computing
	* radar<->world coords we consider the "ratio" of width to height of the map dimensions
	* so that when we draw we preserve the aspect ratio of the map and don't squish it in
	* any direction that would cause the map to be distorted.  Extra blank space is drawn
	* around the radar images to keep the whole radar area covered when the map displayed
	* is "long" or "tall" */
//-------------------------------------------------------------------------------------------------
void W3DRadar::draw( Int pixelX, Int pixelY, Int width, Int height )
{
	// if the local player does not have a radar then we can't draw anything
	if( !rts::localPlayerHasRadar() )
		return;

	//
	// given a upper left corner at pixelX|Y and a width and height to draw into, figure out
	// where we should start and end the image so that the final drawn image has the
	// same ratio as the map and isn't stretched or distorted
	//
	ICoord2D ul, lr;
	findDrawPositions( pixelX, pixelY, width, height, &ul, &lr );

	Int scaledWidth = lr.x - ul.x;
	Int scaledHeight = lr.y - ul.y;

	// draw black border areas where we need map
	Color fillColor = GameMakeColor( 0, 0, 0, 255 );
	Color lineColor = GameMakeColor( 50, 50, 50, 255 );
	if( m_mapExtent.width()/width >= m_mapExtent.height()/height )
	{

		// draw horizontal bars at top and bottom
		TheDisplay->drawFillRect( pixelX, pixelY, width, ul.y - pixelY - 1, fillColor );
		TheDisplay->drawFillRect( pixelX, lr.y + 1, width, pixelY + height - lr.y - 1, fillColor);
		TheDisplay->drawLine(pixelX, ul.y, pixelX + width, ul.y, 1, lineColor);
		TheDisplay->drawLine(pixelX, lr.y + 1, pixelX + width, lr.y + 1, 1, lineColor);

	}
	else
	{

		// draw vertical bars to the left and right
		TheDisplay->drawFillRect( pixelX, pixelY, ul.x - pixelX - 1, height, fillColor );
		TheDisplay->drawFillRect( lr.x + 1, pixelY, width - (lr.x - pixelX) - 1, height, fillColor );
		TheDisplay->drawLine(ul.x, pixelY, ul.x, pixelY + height, 1, lineColor);
		TheDisplay->drawLine(lr.x + 1, pixelY, lr.x + 1, pixelY + height, 1, lineColor);

	}

	// draw the terrain texture
	TheDisplay->drawImage(m_mapRadarImage ? m_mapRadarImage : m_terrainImage, ul.x, ul.y, lr.x, lr.y);

	// refresh the overlay texture once every so many frames
	if( TheGameClient->getFrame() % OVERLAY_REFRESH_RATE == 0 )
	{
		updateObjectTexture(m_overlayTexture);
	}

	// draw the overlay image
 	TheDisplay->drawImage( m_overlayImage, ul.x, ul.y, lr.x, lr.y );

	// draw the shroud image
#if ENABLE_CONFIGURABLE_SHROUD
	if( TheGlobalData->m_shroudOn )
#else
	if (true)
#endif
	{
		const auto mode = RetailFileLayers::enabled() ? Display::DRAW_IMAGE_MULTIPLY : Display::DRAW_IMAGE_ALPHA;
		TheDisplay->drawImage(m_shroudImage, ul.x, ul.y, lr.x, lr.y, 0xFFFFFFFF, mode);
	}

	if (!RetailFileLayers::enabled())
		drawIcons( ul.x, ul.y, scaledWidth, scaledHeight );

	// draw any radar events
	drawEvents( ul.x, ul.y, scaledWidth, scaledHeight );

	if (RetailFileLayers::enabled())
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (const auto* marker : RadarMarkerClientUpdate::activeMarkers())
		{
			const Coord3D* position = marker->getMarkerPosition();
			if (position && now >= marker->getStartFrame())
				drawRetailPing(ul.x, ul.y, scaledWidth, scaledHeight, *position, marker->getMarkerType().str(),
					now - marker->getStartFrame(), 0);
		}
	}

	if( m_reconstructViewBox )
	{
		reconstructViewBox();
	}

	// draw the view region on top of the radar reconstructing if necessary
	drawViewBox( ul.x, ul.y, scaledWidth, scaledHeight );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::refreshTerrain( TerrainLogic *terrain )
{

	// extend base class
	Radar::refreshTerrain( terrain );

	// rebuild the entire terrain texture
	buildTerrainTexture( terrain );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::refreshObjects()
{
	if constexpr (OVERLAY_REFRESH_RATE > 1)
	{
		if (m_overlayTexture != nullptr)
		{
			updateShroudStatus();
			updateObjectTexture(m_overlayTexture);
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::notifyViewChanged()
{
	m_reconstructViewBox = TRUE;
}


///The following is an "archive" of an attempt to foil the mapshroud hack... saved for later, since it is too close to release to try it


/*
 *
	void W3DRadar::renderObjectList( const RadarObject *listHead, TextureClass *texture )
{

	// sanity
	if( listHead == nullptr || texture == nullptr )
		return;

	// get surface for texture to render into
	SurfaceClass *surface = texture->Get_Surface_Level();

	// loop through all objects and draw
	ICoord2D radarPoint;

	Player *player = rts::getObservedOrLocalPlayer();
	const Int playerIndex = player->getPlayerIndex();

	UnsignedByte minAlpha = 8;

	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();

	for( const RadarObject *rObj = listHead; rObj; rObj = rObj->friend_getNext() )
	{
    UnsignedByte h = (UnsignedByte)(rObj->isTemporarilyHidden());
    if ( h )
			continue;

    UnsignedByte a = 0;

		// get object
		const Object *obj = rObj->friend_getObject();
		UnsignedByte r = 1;   // all decoys

		// get the color we're going to draw in
		UnsignedInt c = 0xfe000000;// this is a decoy
    c |= (UnsignedInt)( obj->testStatus( OBJECT_STATUS_STEALTHED ) );//so is this

		// check for shrouded status
		UnsignedByte k =  (UnsignedByte)(obj->getShroudedStatus(playerIndex) > OBJECTSHROUD_PARTIAL_CLEAR);
    if ( k || a)
			continue;	//object is fogged or shrouded, don't render it.

 		//
 		// objects with a local only unit priority will only appear on the radar if they
 		// are controlled by the local player, or if the local player is an observer (cause
		// they are godlike and can see everything)
 		//
 		if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY &&
				obj->getControllingPlayer() != player &&
				player->isPlayerActive() )
 			continue;

    UnsignedByte g = c|a;
    UnsignedByte b = h|a;
		// get object position
		const Coord3D *pos = obj->getPosition();

		// compute object position as a radar blip
		radarPoint.x = pos->x / (m_mapExtent.width() / RADAR_CELL_WIDTH);
		radarPoint.y = pos->y / (m_mapExtent.height() / RADAR_CELL_HEIGHT);


		const UnsignedInt framesForTransition = LOGICFRAMES_PER_SECOND;



		// adjust the alpha for stealth units so they "fade/blink" on the radar for the controller
		// if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY )
		// ML-- What the heck is this? local-only and neutral-observier-viewed units are stealthy?? Since when?
		// Now it twinkles for any stealthed object, whether locally controlled or neutral-observier-viewed
    c = rObj->getColor();

		if( g & r )
		{
		  Real alphaScale = INT_TO_REAL(TheGameLogic->getFrame() % framesForTransition) / (framesForTransition * 0.5f);
      minAlpha <<= 2; // decoy

 			if ( ( obj->isLocallyControlled() == (Bool)a ) && // another decoy, comparing the return of this non-inline with a local
        !obj->testStatus( OBJECT_STATUS_DISGUISED ) &&
        !obj->testStatus( OBJECT_STATUS_DETECTED ) &&
        ++a != 0 && // The trick is that this increment does not occur unless all three above conditions are true
        minAlpha == 32 &&  // tricksy hobbit decoy
        c != 0 )        // ditto
      {
        g = (UnsignedByte)(rObj->getColor());
        continue;
      }

      a |= k | b;
			GameGetColorComponentsWithCheatSpy( c, &r, &g, &b, &a );//this function does not touch the low order bit in 'a'


			if( alphaScale > 0.0f )
				a = REAL_TO_UNSIGNEDBYTE( ((alphaScale - 1.0f) * (255.0f - minAlpha)) + minAlpha );
			else
				a = REAL_TO_UNSIGNEDBYTE( (alphaScale * (255.0f - minAlpha)) + minAlpha );
			c = GameMakeColor( r, g, b, a );

		}




		// draw the blip, but make sure the points are legal
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.x++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.y++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.x--;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );




	}

	surface->Unlock();
	REF_PTR_RELEASE(surface);

}


 *
 */
