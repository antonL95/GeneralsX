#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>

#include "GameClient/ControlBar.h"
#include "GameClient/Image.h"

namespace
{
void buttonImage(const RetailTestCommands::Context& ctx)
{
	CommandCatalog* catalog = CommandCatalog::forINI();
	CommandButton* button = catalog ? catalog->findNonConstCommandButton(AsciiString(ctx.argument)) : nullptr;
	if (button)
		button->cacheButtonImage();
	const Image* image = button ? button->getButtonImage() : nullptr;
	std::fprintf(stderr, "BUTTON-IMAGE frame=%u name=%s found=%d image=%s\n", ctx.frame, ctx.argument,
		button ? 1 : 0, image ? image->getName().str() : "-");
}
}
#endif

namespace RetailTestCommands
{
void registerRetailButtonImageTestCommands()
{
#if !RTS_GENERALS
	registerAction("button-image", buttonImage);
#endif
}
}
