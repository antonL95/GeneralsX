/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//////// BIGFileSystem.cpp ///////////////////////////
// Bryan Cleveland, August 2002
/////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/BIGFileSystem.h"

#include "Common/AudioAffect.h"
#include "Common/ArchiveFile.h"
#include "Common/file.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/LocalFileSystem.h"
#include "Common/Registry.h"
#include "Common/RetailFileLayers.h"

#include "Utility/endian_compat.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(_UNIX)
#include <strings.h>
#include <unistd.h>
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif


static const char *BIGFileIdentifier = "BIGF";

namespace RetailFileLayers
{
	static bool s_modMounted = false;

	bool modMounted()
	{
		return s_modMounted;
	}

	void mountMod()
	{
		s_modMounted = true;
	}

	static AsciiString& baseDirectoryStorage()
	{
		static AsciiString directory;
		return directory;
	}

	void setBaseDirectory(const char* path)
	{
		baseDirectoryStorage() = path;
	}

	const AsciiString& baseDirectory()
	{
		return baseDirectoryStorage();
	}

	const AsciiString& languageDirectory()
	{
		static const AsciiString directory = [] {
			AsciiString path;
			path.format("./lang/%s/", GetRegistryLanguage().str());
			return path;
		}();
		return directory;
	}
}

namespace {
// GeneralsX @bugfix UnicodeApocalypse 11/09/2026 True if the basename starts with "Patch" (e.g. PatchINI.big).
static Bool isPatchArchiveFilename(const AsciiString& archivePath)
{
	const char* raw = archivePath.str();
	const char* lastSlash = strrchr(raw, '/');
	const char* lastBackslash = strrchr(raw, '\\');
	const char* split = lastSlash;
	if (split == nullptr || (lastBackslash != nullptr && lastBackslash > split)) {
		split = lastBackslash;
	}

	const char* baseName = (split != nullptr) ? (split + 1) : raw;

#ifdef _WIN32
	return _strnicmp(baseName, "Patch", 5) == 0;
#else
	return strncasecmp(baseName, "Patch", 5) == 0;
#endif
}
}

BIGFileSystem::BIGFileSystem() : ArchiveFileSystem() {
}

BIGFileSystem::~BIGFileSystem() {
}

void BIGFileSystem::init() {
	DEBUG_ASSERTCRASH(TheLocalFileSystem != nullptr, ("TheLocalFileSystem must be initialized before TheArchiveFileSystem."));
	if (TheLocalFileSystem == nullptr) {
		return;
	}

	TheLocalFileSystem->setAssetRootPath(AsciiString::TheEmptyString);
}

void BIGFileSystem::reset() {
}

void BIGFileSystem::update() {
}

void BIGFileSystem::postProcessLoad() {
}

ArchiveFile * BIGFileSystem::openArchiveFile(const Char *filename) {
	File *fp = TheLocalFileSystem->openFile(filename, File::READ | File::BINARY);
	AsciiString archiveFileName;
	archiveFileName = filename;
	archiveFileName.toLower();
	Int archiveFileSize = 0;
	Int numLittleFiles = 0;

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - opening BIG file %s", filename));

	if (fp == nullptr) {
		DEBUG_CRASH(("Could not open archive file %s for parsing", filename));
		return nullptr;
	}

	AsciiString asciibuf;
	char buffer[_MAX_PATH];
	if (fp->read(buffer, 4) != 4 ||
		(memcmp(buffer, BIGFileIdentifier, 4) != 0 && memcmp(buffer, "BIG4", 4) != 0)) {
		DEBUG_CRASH(("Error reading BIG file identifier in file %s", filename));
		fp->close();
		fp = nullptr;
		return nullptr;
	}

	// read in the file size.
	fp->read(&archiveFileSize, 4);

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - size of archive file is %d bytes", archiveFileSize));

//	char t;

	// read in the number of files contained in this BIG file.
	// change the order of the bytes cause the file size is in reverse byte order for some reason.
	fp->read(&numLittleFiles, 4);
	numLittleFiles = betoh(numLittleFiles);

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - %d are contained in archive", numLittleFiles));
//	for (Int i = 0; i < 2; ++i) {
//		t = buffer[i];
//		buffer[i] = buffer[(4-i)-1];
//		buffer[(4-i)-1] = t;
//	}

	// seek to the beginning of the directory listing.
	fp->seek(0x10, File::START);
	// read in each directory listing.
	ArchivedFileInfo fileInfo;
	ArchiveFile *archiveFile = NEW ArchiveFile(filename, AsciiString::TheEmptyString);

	for (Int i = 0; i < numLittleFiles; ++i) {
		Int filesize = 0;
		Int fileOffset = 0;
		fp->read(&fileOffset, 4);
		fp->read(&filesize, 4);

		filesize = betoh(filesize);
		fileOffset = betoh(fileOffset);

		fileInfo.m_archiveFilename = archiveFileName;
		fileInfo.m_offset = fileOffset;
		fileInfo.m_size = filesize;

		// read in the path name of the file.
		Int pathIndex = -1;
		do {
			++pathIndex;
			fp->read(buffer + pathIndex, 1);
		} while (buffer[pathIndex] != 0);

		Int filenameIndex = pathIndex;
		while ((filenameIndex >= 0) && (buffer[filenameIndex] != '\\') && (buffer[filenameIndex] != '/')) {
			--filenameIndex;
		}

		fileInfo.m_filename = (char *)(buffer + filenameIndex + 1);
		fileInfo.m_filename.toLower();
		buffer[filenameIndex + 1] = 0;

		// GeneralsX @bugfix felipebraz 16/09/2026 Skip dummy/wildcard entries (e.g. Data\* in retail PatchZH.big)
		if (fileInfo.m_filename.isEmpty() ||
			fileInfo.m_filename.find('*') != nullptr ||
			fileInfo.m_filename.find('?') != nullptr) {
			continue;
		}

		AsciiString path;
		path = buffer;

		AsciiString debugpath;
		debugpath = path;
		debugpath.concat(fileInfo.m_filename);
//		DEBUG_LOG(("BIGFileSystem::openArchiveFile - adding file %s to archive file %s, file number %d", debugpath.str(), fileInfo->m_archiveFilename.str(), i));

		archiveFile->addFile(path, &fileInfo);
	}

	archiveFile->attachFile(fp);

	// leave fp open as the archive file will be using it.

	return archiveFile;
}

void BIGFileSystem::closeArchiveFile(const Char *filename) {
	// Need to close the specified big file
	ArchiveFileMap::iterator it =  m_archiveFileMap.find(filename);
	if (it == m_archiveFileMap.end()) {
		return;
	}

	if (stricmp(filename, MUSIC_BIG) == 0) {
		// Stop the current audio
		TheAudio->stopAudio(AudioAffect_Music);

		// No need to turn off other audio, as the lookups will just fail.
	}
	DEBUG_ASSERTCRASH(stricmp(filename, MUSIC_BIG) == 0, ("Attempting to close Archive file '%s', need to add code to handle its shutdown correctly.", filename));

	// may need to do some other processing here first.

	delete (it->second);
	m_archiveFileMap.erase(it);
}

void BIGFileSystem::closeAllArchiveFiles() {
}

void BIGFileSystem::closeAllFiles() {
}

Bool BIGFileSystem::loadOneArchiveFile(const AsciiString& archivePath, Bool overwrite)
{
	// GeneralsX @bugfix UnicodeApocalypse 12/09/2026 Skip archives already loaded (e.g. a ZH_Generals
	// fallback directory nested under the primary root gets scanned by both); reloading corrupts the tree.
	if (m_archiveFileMap.find(archivePath) != m_archiveFileMap.end())
		return FALSE;

	ArchiveFile *archiveFile = openArchiveFile(archivePath.str());
	if (archiveFile == nullptr) {
		return FALSE;
	}

	DEBUG_LOG(("BIGFileSystem::loadArchiveFilesFromDirectory - loading %s into the directory tree.", archivePath.str()));
	loadIntoDirectoryTree(archiveFile, overwrite);
	m_archiveFileMap[archivePath] = archiveFile;
	DEBUG_LOG(("BIGFileSystem::loadArchiveFilesFromDirectory - %s inserted into the archive file map.", archivePath.str()));
	return TRUE;
}

Bool BIGFileSystem::loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite) {
	return loadArchiveFilesFromDirectory(dir, fileMask, overwrite, TRUE);
}

Bool BIGFileSystem::loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite, Bool allowPatchPrecedence) {
	FilenameList filenameList;
	TheLocalFileSystem->getFileListInDirectory(dir, "", fileMask, filenameList, TRUE);

	// GeneralsX @bugfix UnicodeApocalypse 11/09/2026 Patch*.big must win over same-named base archives
	// within this root; allowPatchPrecedence=FALSE keeps a fallback root from outranking the primary one.
	FilenameList patchFilenameList;

	Bool actuallyAdded = FALSE;
	FilenameListIter it = filenameList.begin();
	while (it != filenameList.end()) {
		// TheSuperHackers @bugfix bobtista 18/11/2025 Skip duplicate INIZH.big in Data\INI to prevent CRC mismatches.
		// English, Chinese, and Korean SKUs shipped with two INIZH.big files (one in Run directory, one in Run\Data\INI).
		// The DeleteFile cleanup doesn't work on EA App/Origin installs because the folder is not writable, so we skip loading it instead.
		if (it->endsWithNoCase("Data\\INI\\INIZH.big") || it->endsWithNoCase("Data/INI/INIZH.big")) {
			it++;
			continue;
		}

		if (isPatchArchiveFilename(*it)) {
			patchFilenameList.insert(*it);
		} else if (loadOneArchiveFile(*it, overwrite)) {
			actuallyAdded = TRUE;
		}

		it++;
	}

	FilenameListIter patchIt = patchFilenameList.begin();
	while (patchIt != patchFilenameList.end()) {
		if (loadOneArchiveFile(*patchIt, allowPatchPrecedence ? TRUE : overwrite)) {
			actuallyAdded = TRUE;
		}

		patchIt++;
	}

	return actuallyAdded;
}

void BIGFileSystem::loadRetailArchives(const AsciiString& directory, const AsciiString& namePrefix, Bool overwrite)
{
	FilenameList names;
	TheLocalFileSystem->getFileListInDirectory("", directory, "*.big", names, FALSE);
	std::vector<AsciiString> paths(names.begin(), names.end());
	std::sort(paths.begin(), paths.end(), [](const AsciiString& lhs, const AsciiString& rhs) {
		return RetailFileLayers::archiveNameLess(lhs.str(), rhs.str());
	});
	for (const auto& path : paths)
	{
		const std::string_view fullPath(path.str());
		const auto basename = fullPath.substr(fullPath.find_last_of("/\\") + 1);
		if (namePrefix.isEmpty() || AsciiString(basename.data()).startsWithNoCase(namePrefix))
			loadOneArchiveFile(path, overwrite);
	}
}

void BIGFileSystem::loadModArchives()
{
	if (!RetailFileLayers::isVisible(RetailFileLayers::Layer::ModArchives, RetailFileLayers::modMounted()))
		return;
	if (TheGlobalData->m_modDir.isNotEmpty())
		loadRetailArchives(TheGlobalData->m_modDir, "", TRUE);
	if (TheGlobalData->m_modBIG.isNotEmpty())
		loadOneArchiveFile(TheGlobalData->m_modBIG, TRUE);
}

void BIGFileSystem::loadMods()
{
	const AsciiString language = GetRegistryLanguage();
	loadRetailArchives("./lang/", language, FALSE);
	loadRetailArchives("./", "", FALSE);
	loadRetailArchives("./apt/", "", FALSE);

	if (RetailFileLayers::baseDirectory().isNotEmpty())
	{
		AsciiString root = RetailFileLayers::baseDirectory();
		if (!root.endsWith("/") && !root.endsWith("\\"))
			root.concat('/');
		AsciiString localized = root;
		localized.concat("lang/");
		loadRetailArchives(localized, language, FALSE);
		loadRetailArchives(root, "", FALSE);
	}
}
