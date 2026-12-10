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

// FILE: INIMultiplayer.cpp ///////////////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell, January 2002
// Desc:   Parsing MultiplayerSettings and MultiplayerColor INI entries
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/MultiplayerSettings.h"

void INI::parseMultiplayerSettingsDefinition( INI* ini )
{
	if( TheMultiplayerSettings )
	{
		//
		// if the type of loading we're doing creates override data, we need to
		// be loading into a new override item
		//
		if( ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES )
		{
			DEBUG_CRASH(("Creating an override of MultiplayerSettings!"));
		}
	}
	else
	{
		// we don't have any multiplayer settings instance at all yet, create one
		TheMultiplayerSettings = NEW MultiplayerSettings;
	}

	// parse the ini definition
	ini->initFromINI( TheMultiplayerSettings, TheMultiplayerSettings->getFieldParse() );
	TheMultiplayerSettings->updateStartingMoneyPresets();
}

void INI::parseMultiplayerColorDefinition( INI* ini )
{
	const char *c;
	AsciiString name;
	MultiplayerColorDefinition *multiplayerColorDefinition;

	// read the name
	c = ini->getNextToken();
	name.set( c );

	// find existing item if present, but this type does not allow overrides,
	//so if it exists just overwrite it.
	multiplayerColorDefinition = TheMultiplayerSettings->findMultiplayerColorDefinitionByName( name );
	if( multiplayerColorDefinition == nullptr )
		multiplayerColorDefinition = TheMultiplayerSettings->newMultiplayerColorDefinition( name );

	ini->initFromINI( multiplayerColorDefinition, multiplayerColorDefinition->getFieldParse() );

	multiplayerColorDefinition->setColor(multiplayerColorDefinition->getRGBValue());
	multiplayerColorDefinition->setNightColor(multiplayerColorDefinition->getRGBNightValue());
}

void INI::parseOnlineChatColorDefinition( INI* ini )
{
	const INIFieldParseProc ignoreColor = [](INI* source, void*, void*, const void*) { Color ignored; INI::parseColorInt(source, nullptr, &ignored, nullptr); };
	const FieldParse fields[] =
	{
		{ "Default", ignoreColor, nullptr, 0 },
		{ "CurrentRoom", ignoreColor, nullptr, 0 },
		{ "ChatRoom", ignoreColor, nullptr, 0 },
		{ "Game", ignoreColor, nullptr, 0 },
		{ "GameFull", ignoreColor, nullptr, 0 },
		{ "GameCRCMismatch", ignoreColor, nullptr, 0 },
		{ "PlayerNormal", ignoreColor, nullptr, 0 },
		{ "PlayerOwner", ignoreColor, nullptr, 0 },
		{ "PlayerBuddy", ignoreColor, nullptr, 0 },
		{ "PlayerSelf", ignoreColor, nullptr, 0 },
		{ "PlayerIgnored", ignoreColor, nullptr, 0 },
		{ "ChatNormal", ignoreColor, nullptr, 0 },
		{ "ChatEmote", ignoreColor, nullptr, 0 },
		{ "ChatOwner", ignoreColor, nullptr, 0 },
		{ "ChatOwnerEmote", ignoreColor, nullptr, 0 },
		{ "ChatPriv", ignoreColor, nullptr, 0 },
		{ "ChatPrivEmote", ignoreColor, nullptr, 0 },
		{ "ChatPrivOwner", ignoreColor, nullptr, 0 },
		{ "ChatPrivOwnerEmote", ignoreColor, nullptr, 0 },
		{ "ChatBuddy", ignoreColor, nullptr, 0 },
		{ "ChatSelf", ignoreColor, nullptr, 0 },
		{ "AcceptTrue", ignoreColor, nullptr, 0 },
		{ "AcceptFalse", ignoreColor, nullptr, 0 },
		{ "MapSelected", ignoreColor, nullptr, 0 },
		{ "MapUnselected", ignoreColor, nullptr, 0 },
		{ "MOTD", ignoreColor, nullptr, 0 },
		{ "MOTDHeading", ignoreColor, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	Color unused;
	ini->initFromINI(&unused, fields);
}
