#pragma once

#include "Common/AsciiString.h"

#include <optional>
#include <utility>

class VideoBuffer;
class VideoStreamInterface;

class RetailMenuBackgroundMovie
{
public:
	~RetailMenuBackgroundMovie() { stop(); }

	void draw();
	void stop();
	Bool finished() const { return m_finished; }

private:
	Bool start();
	void advance();
	void measurePicture();

	VideoStreamInterface *m_stream = nullptr;
	VideoBuffer *m_buffer = nullptr;
	std::optional<std::pair<int, int>> m_rows;
	Bool m_failed = FALSE;
	Bool m_rendered = FALSE;
	Bool m_finished = FALSE;
};
