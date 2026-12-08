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

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   Generals
//
// Module:    Video
//
// File name: W3DDevice/GameClient/W3DVideoBuffer.cpp
//
// Created:   10/23/01 TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "Common/GameMemory.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "W3DDevice/GameClient/W3DVideoBuffer.h"

//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Defines
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Types
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------


//============================================================================
// W3DVideoBuffer::W3DVideoBuffer
//============================================================================

W3DVideoBuffer::W3DVideoBuffer(VideoBuffer::Type format, bool captureForLayer)
: VideoBuffer(format),
	m_texture(nullptr),
	m_surface(nullptr),
	m_captureForLayer(captureForLayer)
{

}


//============================================================================
// W3DVideoBuffer::SetBuffer
//============================================================================

Bool W3DVideoBuffer::allocate( UnsignedInt width, UnsignedInt height )
{
	free();

	m_width = width;
	m_height = height;
	m_textureWidth = width;
	m_textureHeight = height;
	unsigned int temp_depth=1;
	TextureLoader::Validate_Texture_Size( m_textureWidth, m_textureHeight, temp_depth);

	WW3DFormat w3dFormat = TypeToW3DFormat(  m_format );

	if ( w3dFormat == WW3D_FORMAT_UNKNOWN )
	{
		return FALSE;
	}

	m_texture  = MSGNEW("TextureClass") TextureClass ( m_textureWidth, m_textureHeight, w3dFormat, MIP_LEVELS_1 );

	if ( m_texture == nullptr )
	{
		return FALSE;
	}

	if ( lock() == nullptr )
	{
		free();
		return FALSE;
	}

	unlock();
	m_captureAllocated = m_captureForLayer;


	return TRUE;
}

//============================================================================
// W3DVideoBuffer::~W3DVideoBuffer
//============================================================================

W3DVideoBuffer::~W3DVideoBuffer()
{
	free();
}

//============================================================================
// W3DVideoBuffer::lock
//============================================================================

void*		W3DVideoBuffer::lock()
{
	void *mem = nullptr;

	if ( m_surface != nullptr || m_stagingLocked )
	{
		unlock();
	}

	if (m_captureAllocated)
	{
		m_pitch = m_textureWidth * Get_Bytes_Per_Pixel(TypeToW3DFormat(m_format));
		m_staging.resize(std::size_t(m_pitch) * m_textureHeight);
		m_stagingLocked = true;
		m_layerWrite = m_staging.data();
		return m_staging.data();
	}

	m_surface = m_texture->Get_Surface_Level();

	if ( m_surface )
	{
		mem = m_surface->Lock( (Int*) &m_pitch );
	}
	if (m_captureAllocated)
		m_layerWrite = static_cast<const std::uint8_t *>(mem);

	return mem;
}

//============================================================================
// W3DVideoBuffer::unlock
//============================================================================

void		W3DVideoBuffer::unlock()
{
	if (m_stagingLocked)
	{
		if (m_captureAllocated)
			Capture_Layer_Frame();
		m_layerWrite = nullptr;
		m_stagingLocked = false;
		return;
	}
	if ( m_surface != nullptr )
	{
		if (m_layerWrite && m_captureAllocated)
			Capture_Layer_Frame();
		m_layerWrite = nullptr;
		m_surface->Unlock();
		m_surface->Release_Ref();
		m_surface = nullptr;
	}
}

void W3DVideoBuffer::Capture_Layer_Frame()
{
	const auto bytes = Get_Bytes_Per_Pixel(TypeToW3DFormat(m_format));
	const auto rowBytes = std::uint64_t(m_width) * bytes;
	if (!bytes || !m_height || rowBytes > m_pitch)
	{
		m_layerFrame.reset();
		return;
	}
	const auto size = std::size_t(m_height - 1) * m_pitch + rowBytes;
	m_layerFrame = std::make_shared<W3DVideoFrameData>(W3DVideoFrameData{
		m_format, m_width, m_height, m_textureWidth, m_textureHeight, m_pitch,
		std::vector<std::uint8_t>(m_layerWrite, m_layerWrite + size)});
}

//============================================================================
// W3DVideoBuffer::valid
//============================================================================

Bool		W3DVideoBuffer::valid()
{
	return m_texture != nullptr;
}

//============================================================================
// W3DVideoBuffer::reset
//============================================================================

void	W3DVideoBuffer::free()
{
	m_captureAllocated = false;
	m_layerFrame.reset();
	unlock();
	m_staging.clear();
	m_staging.shrink_to_fit();

	if ( m_texture )
	{
		unlock();
		m_texture->Release_Ref();
		m_texture = nullptr;
	}
	m_surface = nullptr;

	VideoBuffer::free();
}


//============================================================================
// W3DVideoBuffer::TypeToW3DFormat
//============================================================================

WW3DFormat W3DVideoBuffer::TypeToW3DFormat( VideoBuffer::Type format )
{
	WW3DFormat w3dFormat = WW3D_FORMAT_UNKNOWN;
	switch ( format )
	{
		case TYPE_A8R8G8B8:
			w3dFormat = WW3D_FORMAT_A8R8G8B8;
			break;

		case TYPE_X8R8G8B8:
			w3dFormat = WW3D_FORMAT_X8R8G8B8;
			break;

 		case TYPE_R8G8B8:
			w3dFormat = WW3D_FORMAT_R8G8B8;
			break;

 		case TYPE_R5G6B5:
			w3dFormat = WW3D_FORMAT_R5G6B5;
			break;

 		case TYPE_X1R5G5B5:
			w3dFormat = WW3D_FORMAT_X1R5G5B5;
			break;
	}

	return w3dFormat;
}

//============================================================================
// W3DFormatToType
//============================================================================

VideoBuffer::Type W3DVideoBuffer::W3DFormatToType( WW3DFormat w3dFormat )
{
	Type format = TYPE_UNKNOWN;
	switch ( w3dFormat )
	{
		case WW3D_FORMAT_X8R8G8B8:
				format = VideoBuffer::TYPE_X8R8G8B8;
				break;
		case WW3D_FORMAT_R8G8B8:
				format = VideoBuffer::TYPE_R8G8B8;
				break;
		case WW3D_FORMAT_R5G6B5:
				format = VideoBuffer::TYPE_R5G6B5;
				break;
		case WW3D_FORMAT_X1R5G5B5:
				format = VideoBuffer::TYPE_X1R5G5B5;
				break;
	}

	return format;
}
