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
// Project:    Generals
//
// File name:  W3DDevice/GameClient/W3DVideoBuffer.h
//
// Created:    10/23/01
//
//----------------------------------------------------------------------------

#pragma once

//----------------------------------------------------------------------------
//           Includes
//----------------------------------------------------------------------------

#include "GameClient/VideoPlayer.h"
#include <cstdint>
#include <memory>
#include <vector>

//----------------------------------------------------------------------------
//           Forward References
//----------------------------------------------------------------------------

class TextureClass;
class SurfaceClass;

struct W3DVideoFrameData
{
	VideoBuffer::Type format;
	unsigned width;
	unsigned height;
	unsigned storageWidth;
	unsigned storageHeight;
	unsigned pitch;
	std::vector<std::uint8_t> pixels;
};

//----------------------------------------------------------------------------
//           Type Defines
//----------------------------------------------------------------------------

//===============================
// W3DVideoBuffer
//===============================
/**
  * Video buffer interface class to a W3D TextureClass
	*/
//===============================


class W3DVideoBuffer : public VideoBuffer
{
	protected:

		TextureClass	*m_texture;
		SurfaceClass	*m_surface;

	public:

			explicit W3DVideoBuffer(Type format, bool captureForLayer = false);
		virtual ~W3DVideoBuffer() override;

		virtual	Bool		allocate( UnsignedInt width, UnsignedInt height) override; ///< Allocates buffer
		virtual void		free() override;					///< Free buffer
		virtual	void*		lock() override;					///< Returns memory pointer to start of buffer
		virtual void		unlock() override;				///< Release buffer
		virtual Bool		valid() override;				///< Is the buffer valid to use
		Bool needsDrawWait() const override { return !m_captureAllocated; }

		TextureClass		*texture();			///< Returns texture object
			const std::shared_ptr<const W3DVideoFrameData> &Layer_Frame() const { return m_layerFrame; }

		static WW3DFormat TypeToW3DFormat( VideoBuffer::Type format );
		static VideoBuffer::Type W3DFormatToType( WW3DFormat w3dFormat );

	private:
		void Capture_Layer_Frame();

		const bool m_captureForLayer;
		bool m_captureAllocated = false;
		const std::uint8_t *m_layerWrite = nullptr;
		std::vector<std::uint8_t> m_staging;
		bool m_stagingLocked = false;
		std::shared_ptr<const W3DVideoFrameData> m_layerFrame;
};


//----------------------------------------------------------------------------
//           Inlining
//----------------------------------------------------------------------------

inline TextureClass* W3DVideoBuffer::texture() { return m_texture; }
