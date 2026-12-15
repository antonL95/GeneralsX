#include "PreRTS.h"

#include "GameClient/RetailMenuBackgroundMovie.h"

#include "Common/OptionPreferences.h"
#include "GameClient/Display.h"
#include "GameClient/RetailMenuBackground.h"
#include "GameClient/VideoPlayer.h"

namespace
{
	const char *const videoName = "RetailMenuBackground";
}

Bool RetailMenuBackgroundMovie::start()
{
	if (!TheVideoPlayer)
		return FALSE;
	Video video;
	video.m_filename = OptionPreferences().getMenuBackgroundMovie();
	if (const char *extension = strrchr(video.m_filename.str(), '.'))
		video.m_filename.truncateTo(Int(extension - video.m_filename.str()));
	video.m_internalName = videoName;
	video.m_volume = 0.0f;
	TheVideoPlayer->addVideo(&video);
	m_stream = TheVideoPlayer->open(videoName);
	if (!m_stream)
		return FALSE;
	if (!m_buffer)
	{
		m_buffer = TheDisplay->createVideoBuffer();
		if (!m_buffer || !m_buffer->allocate(m_stream->width(), m_stream->height()))
			return FALSE;
		measurePicture();
	}
	return m_stream != nullptr;
}

void RetailMenuBackgroundMovie::measurePicture()
{
	const VideoBuffer::Type format = m_buffer->format();
	if (format != VideoBuffer::TYPE_X8R8G8B8 && format != VideoBuffer::TYPE_A8R8G8B8)
		return;
	for (;;)
	{
		m_stream->frameRender(m_buffer);
		if (const void *pixels = m_buffer->lock())
		{
			m_rows = RetailMenuBackground::joined(m_rows, RetailMenuBackground::pictureRows(
				static_cast<const std::uint8_t *>(pixels), m_buffer->width(), m_buffer->height(), m_buffer->pitch()));
			m_buffer->unlock();
		}
		const Int index = m_stream->frameIndex();
		m_stream->frameNext();
		if (m_stream->frameIndex() == index)
			break;
	}
	m_stream->close();
	m_stream = TheVideoPlayer->open(videoName);
}

void RetailMenuBackgroundMovie::advance()
{
	if (!m_stream || !m_stream->isFrameReady())
		return;
	m_stream->frameDecompress();
	m_stream->frameRender(m_buffer);
	m_rendered = TRUE;
	const Int index = m_stream->frameIndex();
	m_stream->frameNext();
	if (m_stream->frameIndex() == index)
	{
		m_stream->close();
		m_stream = nullptr;
		m_finished = TRUE;
	}
}

void RetailMenuBackgroundMovie::draw()
{
	if (m_failed)
		return;
	if (!m_finished)
	{
		if (!m_stream && !start())
		{
			stop();
			m_failed = TRUE;
			return;
		}
		advance();
	}
	if (!m_rendered || !m_buffer)
		return;
	const std::pair<int, int> rows = m_rows.value_or(std::pair{0, Int(m_buffer->height())});
	const RetailMenuBackground::Rect area = RetailMenuBackground::cover(TheDisplay->getWidth(), TheDisplay->getHeight(),
		m_buffer->width(), m_buffer->height(), rows.first, rows.second);
	TheDisplay->drawVideoBuffer(m_buffer, Int(area.left), Int(area.top), Int(area.right), Int(area.bottom));
}

void RetailMenuBackgroundMovie::stop()
{
	if (m_stream && TheVideoPlayer)
		m_stream->close();
	m_stream = nullptr;
	delete m_buffer;
	m_buffer = nullptr;
	m_rows.reset();
	m_rendered = FALSE;
	m_failed = FALSE;
	m_finished = FALSE;
}
