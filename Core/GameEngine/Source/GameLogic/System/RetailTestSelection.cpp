#include "PreRTS.h"
#include "GameLogic/RetailTestSelection.h"
#include "GameLogic/RetailTestCommands.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"
#include <algorithm>

namespace
{
RetailTestCommands::SelectionRestore* s_current = nullptr;

const Player* localPlayer()
{
	return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
}

void addOnce(std::vector<ObjectID>& group, ObjectID id)
{
	if (std::find(group.begin(), group.end(), id) == group.end())
		group.push_back(id);
}

void applyMessage(const GameMessage& message, std::vector<ObjectID>& group)
{
	const Int count = message.getArgumentCount();
	switch (message.getType())
	{
	case GameMessage::MSG_DESTROY_SELECTED_GROUP:
		group.clear();
		break;
	case GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP:
		for (Int i = 0; i < count; ++i)
			group.erase(std::remove(group.begin(), group.end(), message.getArgument(i)->objectID), group.end());
		break;
	case GameMessage::MSG_CREATE_SELECTED_GROUP:
	case GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND:
	{
		const Bool createNew = count > 0 && message.getArgument(0)->boolean;
		Bool replaced = FALSE;
		for (Int i = 1; i < count; ++i)
		{
			if (message.getArgumentDataType(i) != ARGUMENTDATATYPE_OBJECTID)
				continue;
			const ObjectID id = message.getArgument(i)->objectID;
			const Object* object = TheGameLogic->findObjectByID(id);
			if (!object || (!createNew && !object->isMassSelectable()))
				continue;
			if (createNew && !replaced)
				group.clear();
			replaced = TRUE;
			addOnce(group, id);
		}
		break;
	}
	default:
		break;
	}
}

std::vector<ObjectID> queuedLogicSelection()
{
	std::vector<ObjectID> group;
	const Player* player = localPlayer();
	if (!player)
		return group;
	if (const Squad* squad = player->getCurrentSelectionSquad())
		group = squad->getObjectIDs();
	for (GameMessageList* list : {static_cast<GameMessageList*>(TheCommandList), static_cast<GameMessageList*>(TheMessageStream)})
	{
		for (GameMessage* message = list ? list->getFirstMessage() : nullptr; message; message = message->next())
		{
			if (message->getPlayerIndex() == player->getPlayerIndex())
				applyMessage(*message, group);
		}
	}
	return group;
}

std::vector<ObjectID> living(const std::vector<ObjectID>& group)
{
	std::vector<ObjectID> result;
	for (const ObjectID id : group)
	{
		const Object* object = TheGameLogic->findObjectByID(id);
		if (object && !object->isDestroyed() && !object->isEffectivelyDead())
			result.push_back(id);
	}
	return result;
}

std::vector<DrawableID> selectedDrawables()
{
	std::vector<DrawableID> result;
	for (const Drawable* draw : *TheInGameUI->getAllSelectedDrawables())
		result.push_back(draw->getID());
	return result;
}

Drawable* livingDrawable(DrawableID id)
{
	Drawable* draw = TheGameClient->findDrawableByID(id);
	const Object* object = draw ? draw->getObject() : nullptr;
	return object && !object->isDestroyed() && !object->isEffectivelyDead() ? draw : nullptr;
}

std::vector<DrawableID> living(const std::vector<DrawableID>& drawables)
{
	std::vector<DrawableID> result;
	for (const DrawableID id : drawables)
	{
		if (livingDrawable(id))
			result.push_back(id);
	}
	return result;
}

template <class ID>
bool sameMembers(std::vector<ID> left, std::vector<ID> right)
{
	std::sort(left.begin(), left.end());
	std::sort(right.begin(), right.end());
	return left == right;
}
}

namespace RetailTestCommands
{
SelectionRestore::SelectionRestore()
{
	m_outer = s_current;
	s_current = this;
	if (!TheInGameUI || !TheGameClient || !TheGameLogic || !TheMessageStream || !localPlayer())
		return;
	m_active = true;
	m_frame = TheGameLogic->getFrame();
	m_drawables = selectedDrawables();
	m_group = queuedLogicSelection();
	m_command = TheInGameUI->getGUICommand();
}

SelectionRestore::~SelectionRestore()
{
	s_current = m_outer;
	if (m_active && !m_keep && localPlayer() && TheGameLogic->getFrame() == m_frame)
		restore();
}

void SelectionRestore::restore() const
{
	const bool drawablesChanged = !sameMembers(selectedDrawables(), m_drawables);
	const bool groupChanged = !sameMembers(queuedLogicSelection(), m_group);
	if (drawablesChanged)
	{
		const std::vector<DrawableID> drawables = living(m_drawables);
		TheInGameUI->deselectAllDrawables();
		for (auto it = drawables.rbegin(); it != drawables.rend(); ++it)
			TheInGameUI->selectDrawable(livingDrawable(*it));
	}

	const std::vector<ObjectID> group = living(m_group);
	if ((drawablesChanged || groupChanged) && !sameMembers(living(queuedLogicSelection()), group))
	{
		if (group.empty())
			TheMessageStream->appendMessage(GameMessage::MSG_DESTROY_SELECTED_GROUP);
		else
		{
			GameMessage* message = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND);
			message->appendBooleanArgument(TRUE);
			for (const ObjectID id : group)
				message->appendObjectIDArgument(id);
		}
	}

	if (TheInGameUI->getGUICommand() != m_command)
		TheInGameUI->setGUICommand(m_command);
}

void keepSelection()
{
	if (s_current)
		s_current->keep();
}
}
