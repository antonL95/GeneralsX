#include "PreRTS.h"

#include "GameClient/UiMotion.h"

#include "Common/File.h"
#include "Common/FileSystem.h"

extern const char *const UiMotionIniText;

void UiMotion::loadDefault()
{
	UiMotion &motion = instance();
	motion.clear();
	std::string error;
	if (!motion.parse(UiMotionIniText, error))
	{
		DEBUG_LOG(("UiMotion: embedded table rejected: %s", error.c_str()));
		motion.clear();
		return;
	}
	if (!TheFileSystem || !TheFileSystem->doesFileExist("Data\\INI\\UiMotion.ini"))
		return;
	File *file = TheFileSystem->openFile("Data\\INI\\UiMotion.ini", File::READ | File::BINARY);
	if (!file)
		return;
	const Int size = file->size();
	std::string text(static_cast<size_t>(size > 0 ? size : 0), '\0');
	file->read(text.data(), size);
	file->close();
	if (!motion.parse(text, error))
		DEBUG_LOG(("UiMotion: Data/INI/UiMotion.ini rejected: %s", error.c_str()));
}
