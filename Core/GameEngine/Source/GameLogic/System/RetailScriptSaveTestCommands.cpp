#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>
#include <cstring>
#include <vector>

#include "Common/Xfer.h"
#include "GameClient/RetailMusicScripts.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
class BufferXfer : public Xfer
{
public:
	BufferXfer(XferMode mode, std::vector<char>& bytes) : m_bytes(bytes) { m_xferMode = mode; }

	virtual void open(AsciiString) override {}
	virtual void close() override {}
	virtual Int beginBlock() override { return 0; }
	virtual void endBlock() override {}
	virtual void skip(Int) override {}
	virtual void xferSnapshot(Snapshot*) override {}

	virtual void xferAsciiString(AsciiString* text) override
	{
		UnsignedInt length = text->getLength();
		xferUnsignedInt(&length);
		std::vector<char> characters(text->str(), text->str() + text->getLength());
		characters.resize(length + 1);
		xferImplementation(characters.data(), length);
		characters[length] = 0;
		*text = characters.data();
	}

protected:
	virtual void xferImplementation(void* data, Int size) override
	{
		if (m_xferMode == XFER_SAVE)
			m_bytes.insert(m_bytes.end(), static_cast<const char*>(data), static_cast<const char*>(data) + size);
		else
			std::memcpy(data, m_bytes.data() + m_position, size);
		m_position += size;
	}

private:
	std::vector<char>& m_bytes;
	std::size_t m_position = 0;
};

void xferMusicFixture(Xfer& xfer)
{
	UnsignedInt none = 0;
	UnsignedInt one = 1;
	AsciiString track = "ScriptSaveFixtureTrack";
	AsciiString flag = "ScriptSaveFixtureFlag";
	AsciiString counter = "ScriptSaveFixtureCounter";
	AsciiString reference = "ScriptSaveFixtureReference";
	Int remaining = 3;
	Int value = 17;
	Bool set = TRUE;
	ObjectID object = static_cast<ObjectID>(5);
	UnsignedInt frame = 200;
	xfer.xferUnsignedInt(&one);
	xfer.xferAsciiString(&track);
	xfer.xferAsciiString(&flag);
	xfer.xferInt(&remaining);
	xfer.xferUnsignedInt(&none);
	xfer.xferUnsignedInt(&none);
	xfer.xferUnsignedInt(&none);
	xfer.xferUnsignedInt(&one);
	xfer.xferAsciiString(&flag);
	xfer.xferBool(&set);
	xfer.xferUnsignedInt(&one);
	xfer.xferAsciiString(&counter);
	xfer.xferInt(&value);
	xfer.xferBool(&set);
	xfer.xferUnsignedInt(&one);
	xfer.xferAsciiString(&reference);
	xfer.xferObjectID(&object);
	xfer.xferUnsignedInt(&frame);
}

std::vector<char> musicFixture()
{
	std::vector<char> bytes;
	BufferXfer save(XFER_SAVE, bytes);
	xferMusicFixture(save);
	return bytes;
}

void setMusic(const RetailTestCommands::Context&)
{
	std::vector<char> bytes = musicFixture();
	BufferXfer load(XFER_LOAD, bytes);
	RetailMusicScripts::xferState(&load);
}

void probeMusic(const RetailTestCommands::Context& ctx)
{
	std::vector<char> bytes;
	BufferXfer save(XFER_SAVE, bytes);
	RetailMusicScripts::xferState(&save);
	std::fprintf(stderr, "TEST script-save music frame=%u same=%d\n", ctx.frame, bytes == musicFixture());
	RetailMusicScripts::reset();
}

Bool hasEmptied(Object& transport)
{
	for (Int i = 0; i < Condition::NUM_ITEMS; ++i)
	{
		if (TheScriptEngine->getConditionTemplate(i)->m_internalName != "UNIT_EMPTIED")
			continue;
		auto* condition = newInstance(Condition)(static_cast<Condition::ConditionType>(i));
		condition->getParameter(0)->friend_setString(transport.getName());
		const Bool result = TheScriptConditions->evaluateCondition(condition);
		deleteInstance(condition);
		return result;
	}
	return FALSE;
}

void load(const RetailTestCommands::Context& ctx)
{
	Object* transport = ctx.requireObject();
	Object* rider = ctx.findTarget();
	if (!transport || !rider || !transport->getContain())
		return;
	transport->setName("ScriptSaveFixtureTransport");
	TheScriptEngine->addObjectToCache(transport);
	transport->getContain()->addToContain(rider);
	std::fprintf(stderr, "TEST script-save load frame=%u emptied=%d count=%u\n", ctx.frame, hasEmptied(*transport),
		transport->getContain()->getContainCount());
}

void unload(const RetailTestCommands::Context& ctx)
{
	Object* transport = ctx.requireObject();
	Object* rider = ctx.findTarget();
	if (!transport || !rider || !transport->getContain())
		return;
	transport->getContain()->removeFromContain(rider);
	std::fprintf(stderr, "TEST script-save unload frame=%u emptied=%d count=%u\n", ctx.frame, hasEmptied(*transport),
		transport->getContain()->getContainCount());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailScriptSaveTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("script-save-music-set", setMusic);
	registerAction("script-save-music-probe", probeMusic);
	registerAction("script-save-load", load);
	registerAction("script-save-unload", unload);
#endif
}
}
