#pragma once

namespace HordeMelee
{
inline bool straightTarget(bool horde, bool ground, bool mobile)
{
	return horde || (ground && mobile);
}
}
