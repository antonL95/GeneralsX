#pragma once

#include "Common/XferDeepCRC.h"

#include <vector>

class XferRecord : public XferDeepCRC
{
public:
	explicit XferRecord(std::vector<unsigned char> &storage) : m_storage(storage) { m_xferMode = XFER_CRC; }

	bool complete() const { return m_complete; }

#if DEEP_CRC_TO_MEMORY
	virtual void xferLogString(const AsciiString &str) override;
#endif

protected:
	virtual void xferImplementation(void *data, Int dataSize) override;

private:
	std::vector<unsigned char> &m_storage;
	bool m_complete = true;
};
