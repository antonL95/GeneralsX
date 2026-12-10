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

// FILE: ExperienceTracker.cpp //////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, February 2002
// Desc:   Keeps track of experience points so Veterance levels can be gained
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Xfer.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AttributeModifierHelper.h"



//-------------------------------------------------------------------------------------------------
ExperienceTracker::ExperienceTracker(Object *parent) :
	m_parent(parent),
	m_currentLevel(LEVEL_REGULAR),
	m_experienceSink(INVALID_ID),
	m_experienceScalar( 1.0f ),
	m_currentExperience(0)
{
	resetTrainable();
}

//-------------------------------------------------------------------------------------------------
ExperienceTracker::~ExperienceTracker()
{
}

//-------------------------------------------------------------------------------------------------
Int ExperienceTracker::getExperienceValue( const Object* killer ) const
{
	// No experience for killing an ally, cheater.
	if( killer->getRelationship( m_parent ) == ALLIES )
		return 0;

	return ExperienceLevelStore::award(m_parent, m_retailThreshold);
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::isTrainable() const
{
	return m_isTrainable && ExperienceLevelStore::nextThreshold(m_parent, 0) != 0;
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setTrainable(Bool trainable)
{
	m_isTrainable = trainable;
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::resetTrainable()
{
	m_isTrainable = m_parent->getTemplate()->isTrainable();
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setExperienceSink( ObjectID sink )
{
	m_experienceSink = sink;
}

//-------------------------------------------------------------------------------------------------
ObjectID ExperienceTracker::getExperienceSink() const
{
	return m_experienceSink;
}

//-------------------------------------------------------------------------------------------------
// Set Level to AT LEAST this... if we are already >= this level, do nothing.
void ExperienceTracker::setMinVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback )
{
	setMinRetailRank(static_cast<Int>(newLevel) + 1, provideFeedback);
	return;
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setVeterancyLevel( VeterancyLevel newLevel, Bool provideFeedback )
{
	setMinRetailRank(static_cast<Int>(newLevel) + 1, provideFeedback);
	return;
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::gainExpForLevel(Int levelsToGain, Bool canScaleForBonus)
{
	return gainRetailLevels(levelsToGain);
}

//-------------------------------------------------------------------------------------------------
Bool ExperienceTracker::canGainExpForLevel(Int levelsToGain) const
{
	{
		const Int current = m_retailThreshold ? m_retailThreshold : ExperienceLevelStore::nextThreshold(m_parent, 0);
		return levelsToGain > 0 && isTrainable() && ExperienceLevelStore::nextThreshold(m_parent, current) != 0;
	}
	Int newLevel = (Int)m_currentLevel + levelsToGain;
	// return true if we can gain levels, even if we can't gain ALL the levels requested
	if (newLevel > LEVEL_LAST)
		newLevel = LEVEL_LAST;
	return (newLevel > m_currentLevel);
}

//-------------------------------------------------------------------------------------------------
void ExperienceTracker::addExperiencePoints( Int experienceGain, Bool canScaleForBonus)
{
	if (Object* recipient = ExperienceLevelStore::recipientFor(m_parent))
		recipient->getExperienceTracker()->addRetailExperience(experienceGain, canScaleForBonus);
	return;

}
//-------------------------------------------------------------------------------------------------
void ExperienceTracker::setExperienceAndLevel( Int experienceIn, Bool provideFeedback )
{
	advanceRetailLevel(experienceIn, provideFeedback);
	return;

}

//-----------------------------------------------------------------------------
void ExperienceTracker::crc( Xfer *xfer )
{
	xfer->xferInt(&m_retailThreshold);
	xfer->xferInt(&m_retailStartingRank);
	xfer->xferReal(&m_retailExperience);
	xferRetailBlocks(xfer, TRUE);
	xfer->xferInt( &m_currentExperience );
	xfer->xferUser( &m_currentLevel, sizeof( VeterancyLevel ) );
	xfer->xferBool(&m_isTrainable);
}

//-----------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize m_isTrainable
	*/
// ----------------------------------------------------------------------------
void ExperienceTracker::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// no need to save the m_parent pointer, it is connected on allocation time
	// m_parent

	// current level
	xfer->xferUser( &m_currentLevel, sizeof( VeterancyLevel ) );

	// current experience
	xfer->xferInt( &m_currentExperience );

	// experience sink
	xfer->xferObjectID( &m_experienceSink );

	// experience scalar
	xfer->xferReal( &m_experienceScalar );

	if (version >= 2)
		xfer->xferBool(&m_isTrainable);
	if (version >= 3)
	{
		xfer->xferInt(&m_retailThreshold);
		xfer->xferInt(&m_retailStartingRank);
		xfer->xferReal(&m_retailExperience);
	}
	xferRetailBlocks(xfer, version >= 4);
}

void ExperienceTracker::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection<Xfer>(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{ "experience-rank-cap", [this](Xfer* transfer) {
			transfer->xferInt(&m_retailRankCap);
		}, [this] {
			m_retailRankCap = 0;
		} }
	});
}

//-----------------------------------------------------------------------------
void ExperienceTracker::loadPostProcess()
{

}

