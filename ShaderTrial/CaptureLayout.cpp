#include "CaptureLayout.h"

#include <stdexcept>
#include <string>

namespace ShaderTrial
{

unsigned attributeLocation(uint32_t usage, uint32_t index)
{
	switch (usage)
	{
		case 0: return 0;
		case 3: return 1;
		case 5: return index < 2 ? 2 + index : 8 + index;
		case 10: return 4 + index;
		case 6: return 6;
		case 7: return 7;
	}
	throw std::runtime_error("unsupported vertex input usage " + std::to_string(usage));
}

}
