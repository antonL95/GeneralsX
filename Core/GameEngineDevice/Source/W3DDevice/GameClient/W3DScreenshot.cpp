/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

#include "W3DDevice/GameClient/W3DScreenshot.h"
#include "Common/GlobalData.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "WWLib/mpsc_intrusive_queue.h"
#include <stb_image_write.h>

#include <mutex>
#include <vector>

#ifndef _WIN32
#include <thread>
#include <filesystem>
#endif

struct ScreenshotThreadData
{
	ScreenshotThreadData()
		: pixelData(nullptr)
	{
		outputPath[0] = '\0';
	}

	~ScreenshotThreadData()
	{
		delete[] pixelData;
	}

	unsigned char* pixelData; // is owner
	unsigned int width;
	unsigned int height;
	unsigned int pitch;
	char userDataDirectory[_MAX_PATH];
	char leafname[_MAX_FNAME];
	char outputPath[_MAX_PATH];
	int quality;
	ScreenshotFormat format;
};

// TheInGameUI is not thread safe, so the screenshot threads cannot show the success message
// themselves. Each thread pushes the written filename onto this queue and the main thread
// shows all pending messages in W3D_UpdateScreenshotMessages, so no message is lost when
// multiple screenshot threads finish within the same frame.
struct ScreenshotWrittenMessage
{
	ScreenshotWrittenMessage* next;
	char leafname[_MAX_FNAME];
};
static MPSCIntrusiveQueue<ScreenshotWrittenMessage> s_screenshotWrittenQueue;

#ifdef _WIN32
static DWORD WINAPI screenshotThreadFunc(LPVOID param)
{
	ScreenshotThreadData* data = static_cast<ScreenshotThreadData*>(param);
#else
static void screenshotThreadFunc(ScreenshotThreadData* data)
{
#endif

	// TheSuperHackers @feature bobtista 08/07/2026 Save screenshots into a Screenshots subfolder
	// to keep the user data root folder tidy.
	char pathname[_MAX_PATH];
	const bool explicitPath = data->outputPath[0] != '\0';
	if (explicitPath)
	{
		strlcpy(pathname, data->outputPath, ARRAY_SIZE(pathname));
	}
	else
	{
		strlcpy(pathname, data->userDataDirectory, ARRAY_SIZE(pathname));
#ifdef _WIN32
		strlcat(pathname, "Screenshots\\", ARRAY_SIZE(pathname));
		CreateDirectory(pathname, nullptr);
#else
		strlcat(pathname, "Screenshots/", ARRAY_SIZE(pathname));
		std::error_code ec;
		std::filesystem::create_directory(pathname, ec);
#endif
		strlcat(pathname, data->leafname, ARRAY_SIZE(pathname));
	}

	const unsigned int width = data->width;
	const unsigned int height = data->height;

	unsigned char* image = new unsigned char[3 * width * height];
	for (unsigned int y = 0; y < height; ++y)
	{
		const unsigned int* srcLine = reinterpret_cast<const unsigned int*>(data->pixelData + y * data->pitch);
		for (unsigned int x = 0; x < width; ++x)
		{
			const unsigned int argb = srcLine[x];
			const unsigned int index = 3 * (x + y * width);
			image[index + 0] = (unsigned char)(argb >> 16);
			image[index + 1] = (unsigned char)(argb >> 8);
			image[index + 2] = (unsigned char)(argb >> 0);
		}
	}

	int success = 0;
	switch (data->format)
	{
		case SCREENSHOT_JPEG:
			success = stbi_write_jpg(pathname, width, height, 3, image, data->quality);
			break;
		case SCREENSHOT_PNG:
			success = stbi_write_png(pathname, width, height, 3, image, width * 3);
			break;
	}

	if (success && !explicitPath)
	{
		ScreenshotWrittenMessage* message = new ScreenshotWrittenMessage;
		strlcpy(message->leafname, data->leafname, ARRAY_SIZE(message->leafname));
		s_screenshotWrittenQueue.Push(message);
	}
	else if (!success)
	{
		DEBUG_LOG(("Failed to write screenshot %s", pathname));
	}

	delete[] image;
	delete data;

#ifdef _WIN32
	return success;
#endif
}

void W3D_UpdateScreenshotMessages()
{
	ScreenshotWrittenMessage* message = s_screenshotWrittenQueue.Flush();
	while (message != nullptr)
	{
		UnicodeString ufileName;
		ufileName.translate(message->leafname);
		TheInGameUI->message(TheGameText->fetch("GUI:ScreenCapture"), ufileName.str());
		ScreenshotWrittenMessage* next = message->next;
		delete message;
		message = next;
	}
}

namespace
{
std::mutex s_requestMutex;
std::vector<W3DScreenshotRequest> s_requests;
}

void W3D_TakeCompressedScreenshot(ScreenshotFormat format, Int jpegQuality, bool synchronous, const char* outputPath)
{
	static constexpr const char* const ScreenshotFormatExtensions[] = { "jpg", "png" };
	static_assert(ARRAY_SIZE(ScreenshotFormatExtensions) == SCREENSHOT_FORMAT_COUNT, "Incorrect array size");

	W3DScreenshotRequest request;
	SYSTEMTIME st;
	GetLocalTime(&st);
	snprintf(request.leafname, ARRAY_SIZE(request.leafname), "sshot_%04d%02d%02d_%02d%02d%02d_%03d.%s",
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
		ScreenshotFormatExtensions[format]);
	request.format = format;
	request.quality = jpegQuality;
	request.synchronous = synchronous;
	strlcpy(request.userDataDirectory, TheGlobalData->getPath_UserData().str(), ARRAY_SIZE(request.userDataDirectory));
	strlcpy(request.outputPath, outputPath ? outputPath : "", ARRAY_SIZE(request.outputPath));

	const std::lock_guard<std::mutex> lock(s_requestMutex);
	s_requests.push_back(request);
}

std::vector<W3DScreenshotRequest> W3D_TakeScreenshotRequests()
{
	const std::lock_guard<std::mutex> lock(s_requestMutex);
	std::vector<W3DScreenshotRequest> requests;
	requests.swap(s_requests);
	return requests;
}

void W3D_WriteScreenshots(const std::vector<W3DScreenshotRequest>& requests, const unsigned char* bgra,
	unsigned int width, unsigned int height, unsigned int pitch)
{
	for (const W3DScreenshotRequest& request : requests)
	{
		ScreenshotThreadData* threadData = new ScreenshotThreadData();
		threadData->width = width;
		threadData->height = height;
		threadData->pitch = pitch;
		threadData->quality = request.quality;
		threadData->format = request.format;
		strlcpy(threadData->userDataDirectory, request.userDataDirectory, ARRAY_SIZE(threadData->userDataDirectory));
		strlcpy(threadData->leafname, request.leafname, ARRAY_SIZE(threadData->leafname));
		strlcpy(threadData->outputPath, request.outputPath, ARRAY_SIZE(threadData->outputPath));
		threadData->pixelData = new unsigned char[pitch * height];
		memcpy(threadData->pixelData, bgra, pitch * height);

		if (request.synchronous)
		{
			screenshotThreadFunc(threadData);
			continue;
		}
#ifdef _WIN32
		const HANDLE hThread = CreateThread(nullptr, 0, screenshotThreadFunc, threadData, 0, nullptr);
		if (hThread)
			CloseHandle(hThread);
		else
			delete threadData;
#else
		std::thread t(screenshotThreadFunc, threadData);
		t.detach();
#endif
	}
}
