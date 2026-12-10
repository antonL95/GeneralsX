#include "PreRTS.h"

#include "Common/XferRecord.h"

#include <cstring>

void XferRecord::xferImplementation(void *data, Int dataSize)
{
	const std::uint32_t size = data != nullptr ? static_cast<std::uint32_t>(dataSize) : 0u;
	const std::size_t padded = (static_cast<std::size_t>(size) + 3u) & ~static_cast<std::size_t>(3u);
	const std::size_t begin = m_storage.size();
	if (!m_complete || padded + sizeof(size) > m_storage.capacity() - begin)
	{
		m_complete = false;
		return;
	}
	m_storage.resize(begin + sizeof(size) + padded);
	std::memcpy(m_storage.data() + begin, &size, sizeof(size));
	if (size != 0)
		std::memcpy(m_storage.data() + begin + sizeof(size), data, size);
}

#if DEEP_CRC_TO_MEMORY
void XferRecord::xferLogString(const AsciiString &str)
{
	xferUser(const_cast<char *>(str.str()), str.getLength());
}
#endif
