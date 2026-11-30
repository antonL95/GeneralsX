#pragma once

#include <vector>

#include "Common/GameType.h"
#include "Lib/BaseType.h"

class CommandButton;

namespace RetailTestCommands
{
class SelectionRestore
{
public:
	SelectionRestore();
	~SelectionRestore();
	SelectionRestore(const SelectionRestore&) = delete;
	SelectionRestore& operator=(const SelectionRestore&) = delete;

	void keep() { m_keep = true; }

private:
	void restore() const;

	std::vector<DrawableID> m_drawables;
	std::vector<ObjectID> m_group;
	const CommandButton* m_command = nullptr;
	SelectionRestore* m_outer = nullptr;
	UnsignedInt m_frame = 0;
	bool m_keep = false;
	bool m_active = false;
};
}
