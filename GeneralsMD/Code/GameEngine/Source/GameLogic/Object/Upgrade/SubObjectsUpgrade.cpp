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

// FILE: SubObjectsUpgrade.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	Created:	September 2002
//
//	Filename: SubObjectsUpgrade.cpp
//
//	Author:		Kris Morness
//
//	Purpose:	Shows or hides a list of subobjects based on upgrade statii. It
//            will override any animation subobjects states.
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_OBJECT_STATUS_NAMES
#include "Common/ModuleFactory.h"
#include "Common/Player.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SubObjectsUpgrade.h"
#include "Common/RetailRegistryDump.h"

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
namespace
{
void parseUpgradeTexture(INI* ini, void*, void* store, const void*)
{
	AsciiString original = ini->getNextAsciiString();
	ini->getNextToken();
	AsciiString replacement = ini->getNextAsciiString();
	static_cast<std::vector<std::pair<AsciiString, AsciiString>>*>(store)->emplace_back(original, replacement);
}
}

void SubObjectsUpgradeModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpgradeModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "ShowSubObjects", INI::parseAsciiStringVectorAppend, nullptr, offsetof( SubObjectsUpgradeModuleData, m_showSubObjectNames ) },
		{ "HideSubObjects", INI::parseAsciiStringVectorAppend, nullptr, offsetof( SubObjectsUpgradeModuleData, m_hideSubObjectNames ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
	{
		static const FieldParse retailFields[] =
		{
			{ "UpgradeTexture", parseUpgradeTexture, nullptr, offsetof(SubObjectsUpgradeModuleData, m_upgradeTextures) },
			{ "ExcludeSubobjects", INI::parseAsciiStringVectorAppend, nullptr, offsetof(SubObjectsUpgradeModuleData, m_excludeSubObjects) },
			{ "FadeTimeInSeconds", INI::parseReal, nullptr, offsetof(SubObjectsUpgradeModuleData, m_fadeTimeInSeconds) },
			{ "WaitBeforeFadeInSeconds", INI::parseReal, nullptr, offsetof(SubObjectsUpgradeModuleData, m_waitBeforeFadeInSeconds) },
			{ "RecolorHouse", INI::parseBool, nullptr, offsetof(SubObjectsUpgradeModuleData, m_recolorHouse) },
			{ "SkipFadeOnCreate", INI::parseBool, nullptr, offsetof(SubObjectsUpgradeModuleData, m_skipFadeOnCreate) },
			{ "HideSubObjectsOnRemove", INI::parseBool, nullptr, offsetof(SubObjectsUpgradeModuleData, m_hideSubObjectsOnRemove) },
			{ "UnHideSubObjectsOnRemove", INI::parseBool, nullptr, offsetof(SubObjectsUpgradeModuleData, m_unHideSubObjectsOnRemove) },
			{ "CustomAnimAndDuration", SpecialPowerAnimation::parse, nullptr, offsetof(SubObjectsUpgradeModuleData, m_upgradeAnimation) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(retailFields);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SubObjectsUpgrade::SubObjectsUpgrade( Thing *thing, const ModuleData* moduleData ) : UpgradeModule( thing, moduleData )
{
	m_creationFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SubObjectsUpgrade::~SubObjectsUpgrade()
{
}

void SubObjectsUpgrade::onDrawableBoundToObject()
{
	Drawable* draw = getObject()->getDrawable();
	if (!draw)
		return;
	if (isAlreadyUpgraded())
	{
		applyUpgrade(FALSE);
		return;
	}
	const SubObjectsUpgradeModuleData* data = getSubObjectsUpgradeModuleData();
	if (data->m_showSubObjectNames.empty())
		return;
	const ObjectID id = getObject()->getID();
	for (const AsciiString& name : data->m_showSubObjectNames)
		TheGameLogic->showDrawableSubObject(id, name, FALSE);
	TheGameLogic->updateDrawableSubObjects(id);
}

Bool SubObjectsUpgrade::canFade() const
{
	const UnsignedInt creationFrames = 3;
	return TheGameLogic &&
		!getSubObjectsUpgradeModuleData()->m_skipFadeOnCreate &&
		(getObject()->getProducerID() != INVALID_ID ||
			TheGameLogic->getFrame() - m_creationFrame >= creationFrames);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void SubObjectsUpgrade::upgradeImplementation()
{
	if (applyUpgrade(!isAlreadyUpgraded() && canFade()))
		setUpgradeAnimation(TRUE);
}

Bool SubObjectsUpgrade::applyUpgrade(Bool animate)
{
	const SubObjectsUpgradeModuleData *data = getSubObjectsUpgradeModuleData();
	UpgradeMaskType activation, conflicting;
	getUpgradeActivationMasks( activation, conflicting );

	//First make sure we have the right combination of upgrades

	if( getObject()->getObjectCompletedUpgradeMask().testForAny( conflicting ) )
	{
		//If it has ANY of the conflicting OBJECT upgrades, then don't do it!
		return FALSE;
	}
	if( getObject()->getControllingPlayer()->getCompletedUpgradeMask().testForAny( conflicting ) )
	{
		//If it has ANY of the conflicting PLAYER upgrades, then don't do it!
		return FALSE;
	}

	Object *obj = getObject();
	if( obj->getDrawable() )
	{
		const ObjectID id = obj->getID();
		const Real fade = animate ? data->m_fadeTimeInSeconds * LOGICFRAMES_PER_SECONDS_REAL : 0.0f;
		const Real wait = animate ? data->m_waitBeforeFadeInSeconds * LOGICFRAMES_PER_SECONDS_REAL : 0.0f;
		std::vector<AsciiString>::const_iterator subObjectName;
		Bool updateSubObjects = false;

		for( subObjectName = data->m_showSubObjectNames.begin(); subObjectName != data->m_showSubObjectNames.end(); ++subObjectName )
		{
			TheGameLogic->showDrawableSubObject(id, *subObjectName, true, fade, wait);
			updateSubObjects = true;
		}

		for( subObjectName = data->m_hideSubObjectNames.begin(); subObjectName != data->m_hideSubObjectNames.end(); ++subObjectName )
		{
			TheGameLogic->showDrawableSubObject(id, *subObjectName, false, fade, wait);
			updateSubObjects = true;
		}

		if (!data->m_upgradeTextures.empty())
		{
			setUpgradeExecuted(TRUE);
			updateSubObjects = TRUE;
		}

		if( updateSubObjects )
		{
			TheGameLogic->updateDrawableSubObjects(id);
		}
	}
	return TRUE;
}

//------------------------------------------------------------------------------------------------
Bool SubObjectsUpgrade::resetUpgrade(const UpgradeMaskType& keyMask)
{
	if (!UpgradeModule::resetUpgrade(keyMask))
		return FALSE;

	const auto* data = getSubObjectsUpgradeModuleData();
	if (getObject()->getDrawable())
	{
		const ObjectID id = getObject()->getID();
		const Bool animate = canFade();
		const Real fade = animate ? data->m_fadeTimeInSeconds * LOGICFRAMES_PER_SECONDS_REAL : 0.0f;
		const Real wait = animate ? data->m_waitBeforeFadeInSeconds * LOGICFRAMES_PER_SECONDS_REAL : 0.0f;
		if (data->m_hideSubObjectsOnRemove)
		{
			for (const AsciiString& name : data->m_showSubObjectNames)
				TheGameLogic->showDrawableSubObject(id, name, FALSE, fade, wait);
		}
		if (data->m_unHideSubObjectsOnRemove)
		{
			for (const AsciiString& name : data->m_hideSubObjectNames)
				TheGameLogic->showDrawableSubObject(id, name, TRUE, fade, wait);
		}
		if (data->m_hideSubObjectsOnRemove || data->m_unHideSubObjectsOnRemove || !data->m_upgradeTextures.empty())
			TheGameLogic->updateDrawableSubObjects(id);
	}
	setUpgradeAnimation(FALSE);
	return TRUE;
}

void SubObjectsUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc(xfer);
	xferRetailBlocks(xfer, TRUE);
}

void SubObjectsUpgrade::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpgradeModule::xfer(xfer);
	xferRetailBlocks(xfer, version >= 2);
}

void SubObjectsUpgrade::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{"subobject-creation-frame", [this](Xfer* block) { block->xferUnsignedInt(&m_creationFrame); }, {}},
	});
}

//------------------------------------------------------------------------------------------------
void SubObjectsUpgrade::loadPostProcess()
{

	// extend base class
	UpgradeModule::loadPostProcess();

}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

const RetailRegistryDump::Registration kDumpUpgradeTexture(parserAddress(parseUpgradeTexture), "list_of:astr",
	[](const unsigned char* field, const void*, const unsigned char*) { return DecodedField{ RetailRegistryDump::joinedText(stored<std::vector<std::pair<AsciiString, AsciiString>>>(field), [](const std::pair<AsciiString, AsciiString>& pair) { return std::string(pair.first.str()) + " " + pair.second.str(); }) }; });
}
