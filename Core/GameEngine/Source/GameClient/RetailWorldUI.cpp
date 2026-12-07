#include "PreRTS.h"

#include "GameClient/RetailWorldUI.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <set>
#include <string_view>
#include <vector>

#include "Common/GameUtility.h"
#include "GameClient/SelectionXlat.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RetailFileLayers.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/RadiusDecal.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Image.h"
#include "GameClient/View.h"
#include "GameLogic/FormationAssistant.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeContain.h"
#if !RTS_GENERALS
#include "GameLogic/Module/LifetimeUpdate.h"
#endif
#include "GameLogic/Module/TerrainResourceBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "Lib/trig.h"
#include "WWMath/wwmath.h"

namespace
{
struct Circle
{
	Coord3D center;
	Real radius;
};

Bool isVisibleSelectionDrawable(Drawable* draw)
{
	const Object* object = draw ? draw->getObject() : nullptr;
	return object && !object->isEffectivelyDead() && object->isLogicallyVisible() &&
		!draw->isDrawableEffectivelyHidden() &&
		!draw->getFullyObscuredByShroud();
}

Bool isVisibleUnit(Drawable* draw)
{
	return isVisibleSelectionDrawable(draw) && !draw->getObject()->isKindOf(KINDOF_STRUCTURE);
}

Bool drawsHordeRank(const HordeContain& horde, const Object& member)
{
	if (horde.isBannerCarrier(&member))
		return TRUE;

	const auto& members = *horde.getContainedItemsList();
	const auto first = std::ranges::find_if(members, [](const Object* candidate) {
		return !candidate->isEffectivelyDead();
	});
	return first != members.end() && *first == &member &&
		std::ranges::none_of(members, [&horde](const Object* candidate) {
			return !candidate->isEffectivelyDead() && horde.isBannerCarrier(candidate);
		});
}

Bool usesEvilRankPips(const Object& object)
{
	const AsciiString& side = object.getTemplate()->getDefaultOwningSide();
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate* faction = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (faction->getSide() == side)
			return faction->isEvil();
	}
	return FALSE;
}

void drawRank(const Object& object, Int rank, Int center, Int barTop)
{
	if (!TheMappedImageCollection)
		return;

	constexpr Int ranksPerStar = 5;
	constexpr Real rankBottomAboveHealthBar = 2.0f;
	const Real zoom = TheTacticalView->getZoom();
	if (zoom <= 0.0f)
		return;

	const Real scaleX = TheDisplay->getWidth() / (2048.0f * zoom);
	const Real scaleY = TheDisplay->getHeight() / (1536.0f * zoom);
	const Real gapX = 2.0f * scaleX;
	const Real gapY = 2.0f * scaleY;
	const Bool evil = usesEvilRankPips(object);
	const Image* dot = TheMappedImageCollection->findImageByName(evil ? "Evil_Vet_Dot" : "Good_Vet_Dot");
	const Image* star = TheMappedImageCollection->findImageByName(evil ? "Evil_Vet" : "Good_Vet");
	const auto drawRow = [&](const Image* image, Int count, Real bottom) {
		if (!image || count == 0)
			return;
		const Real width = image->getImageWidth() * scaleX;
		const Real top = bottom - image->getImageHeight() * scaleY;
		const Real rowWidth = count * width + (count - 1) * gapX;
		for (Int index = 0; index < count; ++index)
		{
			const Real left = center - rowWidth * 0.5f + index * (width + gapX);
			TheDisplay->drawImage(image, static_cast<Int>(left), static_cast<Int>(top),
				static_cast<Int>(left + width), static_cast<Int>(bottom));
		}
	};

	const Real dotBottom = barTop - rankBottomAboveHealthBar;
	const Real dotHeight = dot ? dot->getImageHeight() * scaleY : 0.0f;
	drawRow(dot, rank % ranksPerStar, dotBottom);
	drawRow(star, rank / ranksPerStar, dotBottom - dotHeight - gapY);
}

void groundLine(View& view, Coord3D start, Coord3D end, Real width, Color color)
{
	start.z = TheTerrainLogic->getGroundHeight(start.x, start.y) + 1.0f;
	end.z = TheTerrainLogic->getGroundHeight(end.x, end.y) + 1.0f;
	ICoord2D a, b;
	if (view.worldToScreenTriReturn(&start, &a) != View::WTS_INVALID &&
		view.worldToScreenTriReturn(&end, &b) != View::WTS_INVALID &&
		(a.x != b.x || a.y != b.y))
	{
		Int x, y;
		view.getOrigin(&x, &y);
		const Int margin = static_cast<Int>(std::ceil(width));
		if (std::max(a.x, b.x) < x - margin || std::min(a.x, b.x) >= x + view.getWidth() + margin ||
			std::max(a.y, b.y) < y - margin || std::min(a.y, b.y) >= y + view.getHeight() + margin)
			return;
		TheDisplay->drawLine(a.x, a.y, b.x, b.y, width, color);
	}
}

Coord3D onCircle(const Circle& circle, Real angle, Real offset = 0.0f)
{
	return {circle.center.x + (circle.radius + offset) * std::cos(angle),
		circle.center.y + (circle.radius + offset) * std::sin(angle), circle.center.z};
}

Circle unitCircle(const Drawable& draw, Bool hordeMember)
{
	const Real radius = draw.getDrawableGeometryInfo().getMajorRadius();
	return {*draw.getPosition(), hordeMember ? std::max(14.0f, radius + 6.0f) :
		std::max(10.0f, radius + 3.0f)};
}

void drawUnitCircle(View& view, const Drawable& draw, Bool preview)
{
	const Circle circle = unitCircle(draw, FALSE);
	const Color color = preview ? GameMakeColor(244, 219, 116, 95) : GameMakeColor(119, 255, 73, 240);
	constexpr Int segments = 48;
	for (Int index = 0; index < segments; ++index)
	{
		if (!preview && index % 6 == 0)
			continue;
		const Real start = index * (WWMATH_TWO_PI / segments);
		const Real end = (index + 1) * (WWMATH_TWO_PI / segments);
		groundLine(view, onCircle(circle, start), onCircle(circle, end), 1.4f, color);
	}
}

void drawMergedCircles(View& view, const std::vector<Circle>& circles, Color houseColor, Int opacity)
{
	const Color stroke = (houseColor & 0x00FFFFFF) | (opacity << 24);
	const Color glow = (houseColor & 0x00FFFFFF) | ((opacity / 3) << 24);
	std::vector<Real> cuts;
	for (size_t index = 0; index < circles.size(); ++index)
	{
		const Circle& circle = circles[index];
		cuts.clear();
		cuts.push_back(0.0f);
		cuts.push_back(WWMATH_TWO_PI);
		Bool fullyCovered = FALSE;
		for (size_t otherIndex = 0; otherIndex < circles.size(); ++otherIndex)
		{
			if (index == otherIndex)
				continue;
			const Circle& other = circles[otherIndex];
			const Real dx = other.center.x - circle.center.x;
			const Real dy = other.center.y - circle.center.y;
			const Real distance = std::sqrt(dx * dx + dy * dy);
			if (distance + circle.radius <= other.radius &&
				(distance > 0.0f || circle.radius < other.radius || otherIndex < index))
			{
				fullyCovered = TRUE;
				break;
			}
			if (distance >= circle.radius + other.radius || distance <= std::abs(circle.radius - other.radius))
				continue;
			const Real bearing = std::atan2(dy, dx);
			const Real offset = std::acos(std::clamp((distance * distance + circle.radius * circle.radius -
				other.radius * other.radius) / (2.0f * distance * circle.radius), -1.0f, 1.0f));
			for (Real angle : {bearing - offset, bearing + offset})
				cuts.push_back(angle < 0.0f ? angle + WWMATH_TWO_PI : angle);
		}
		if (fullyCovered)
			continue;

		std::sort(cuts.begin(), cuts.end());
		for (size_t cut = 1; cut < cuts.size(); ++cut)
		{
			const Real start = cuts[cut - 1], end = cuts[cut];
			if (end - start < 0.0001f)
				continue;
			const Coord3D midpoint = onCircle(circle, (start + end) * 0.5f);
			Bool covered = FALSE;
			for (size_t otherIndex = 0; otherIndex < circles.size(); ++otherIndex)
			{
				if (index == otherIndex)
					continue;
				const Circle& other = circles[otherIndex];
				const Real dx = midpoint.x - other.center.x;
				const Real dy = midpoint.y - other.center.y;
				if ((other.radius != circle.radius || other.center.x != circle.center.x ||
					 other.center.y != circle.center.y) && dx * dx + dy * dy < other.radius * other.radius)
				{
					covered = TRUE;
					break;
				}
			}
			if (covered)
				continue;

			const Int segments = std::max(1, static_cast<Int>(std::ceil((end - start) * std::max(9.0f, circle.radius * 0.3f))));
			for (Int step = 0; step < segments; ++step)
			{
				const Real a = start + (end - start) * step / segments;
				const Real b = start + (end - start) * (step + 1) / segments;
				const Coord3D first = onCircle(circle, a);
				const Coord3D last = onCircle(circle, b);
				groundLine(view, first, last, 3.0f, glow);
				groundLine(view, first, last, 1.3f, stroke);
				if (step % 4 == 1)
					groundLine(view, first, onCircle(circle, a + (b - a) * 0.55f, 3.0f), 1.0f, stroke);
			}
		}
	}
}

struct DecalMask
{
	std::vector<UnsignedByte> alpha;
	Int width = 0;
	Int height = 0;
};

const DecalMask& getDecalMask(const AsciiString& name)
{
	static std::map<std::string, DecalMask> masks;
	auto [entry, inserted] = masks.try_emplace(name.str());
	if (inserted && !name.isEmpty())
	{
		auto& mask = entry->second;
		TheDisplay->readTextureAlpha(name, mask.alpha, mask.width, mask.height);
	}
	return entry->second;
}

void stampDecalMask(const DecalMask& source, std::vector<UnsignedByte>& combined, Int size,
	Real x, Real y, Real radius)
{
	if (source.alpha.empty())
		return;
	const Int left = std::max(1, static_cast<Int>(std::ceil(x - radius)));
	const Int right = std::min(size - 1, static_cast<Int>(std::floor(x + radius)) + 1);
	const Int top = std::max(1, static_cast<Int>(std::ceil(y - radius)));
	const Int bottom = std::min(size - 1, static_cast<Int>(std::floor(y + radius)) + 1);
	const Real scale = 0.5f / radius;
	for (Int row = top; row < bottom; ++row)
	{
		const Int v = std::min(source.height - 1, static_cast<Int>((0.5f + (row - y) * scale) * source.height));
		for (Int column = left; column < right; ++column)
		{
			const Int u = std::min(source.width - 1, static_cast<Int>((0.5f + (column - x) * scale) * source.width));
			UnsignedByte& alpha = combined[row * size + column];
			alpha = std::max(alpha, source.alpha[v * source.width + u]);
		}
	}
}

Real selectionRadius(const ExperienceLevelStore::SelectionDecal& decal, Real radius)
{
	const Real minimum = std::max(0.0f, decal.minRadius);
	const Real maximum = decal.maxRadius > 0.0f ? std::max(decal.maxRadius, minimum) : std::max(minimum, radius);
	return std::clamp(radius, minimum, maximum);
}

Real singleSelectionWidth(const ExperienceLevelStore::SelectionDecal& decal)
{
	return std::min(decal.minRadius, decal.maxRadius);
}

Int throbbingSelectionAlpha(const ExperienceLevelStore::SelectionDecal& decal, UnsignedInt clientFrame)
{
	constexpr Real ClientFramesPerMillisecond = 0.03f;
	const UnsignedInt period = std::max<UnsignedInt>(1,
		static_cast<UnsignedInt>(std::ceil(ClientFramesPerMillisecond * decal.opacityThrobTime)));
	const Real phase = static_cast<Real>(clientFrame % period) * WWMATH_TWO_PI / static_cast<Real>(period);
	const Real pulse = (std::sin(phase) + 1.0f) * 0.5f;
	const Real opacity = decal.opacityMin + pulse * (decal.opacityMax - decal.opacityMin);
	return std::clamp(static_cast<Int>(opacity * 255.0f), 0, 255);
}

Bool ownedByLocalPlayer(const Object& object)
{
	return !ThePlayerList || object.getControllingPlayer() == ThePlayerList->getLocalPlayer();
}

Color selectionTint(const Object& object)
{
	const Player* owner = object.getControllingPlayer();
	return owner ? owner->getPlayerColor() | 0xFF000000 : 0xFFFFFFFF;
}

Bool drawMergedSelection(std::vector<Circle>& circles, const ExperienceLevelStore::SelectionDecal& decal,
	Bool horde, Color tint, WorldGroundDecal& projection)
{
	const auto& rank = getDecalMask(decal.texture);
	const auto& outline = getDecalMask(decal.texture2);
	if (circles.empty() || (rank.alpha.empty() && outline.alpha.empty()))
		return FALSE;

	Coord3D center{};
	for (const Circle& circle : circles)
	{
		center.x += circle.center.x;
		center.y += circle.center.y;
		center.z += circle.center.z;
	}
	center.x /= circles.size();
	center.y /= circles.size();
	center.z /= circles.size();
	Real radius = 0.0f;
	constexpr Real stampExtentScale = 1.4f;
	const Real memberMinimum = horde ? decal.minRadius / std::sqrt(static_cast<Real>(circles.size())) : 0.0f;
	for (Circle& circle : circles)
	{
		circle.radius = std::max(circle.radius, memberMinimum);
		radius = std::max(radius, std::max(std::abs(circle.center.x - center.x),
			std::abs(circle.center.y - center.y)) + circle.radius * stampExtentScale);
	}
	if (horde)
		radius = selectionRadius(decal, radius);

	const Real opacity = std::clamp(decal.opacityMax, 0.0f, 1.0f);
	if (TheGlobalData->m_useSimpleHordeDecals)
	{
		const Real simpleOpacity = TheGlobalData->m_useSimpleMergeDecals ?
			opacity * TheGlobalData->m_opacityOfSimpleMergeDecals : opacity;
		const Int alpha = static_cast<Int>(std::clamp(simpleOpacity, 0.0f, 1.0f) * 255);
		projection.set(decal.texture, center, radius * 2.0f, radius * 2.0f, alpha, tint);
		return TRUE;
	}

	constexpr Int size = 128;
	const Real pixelScale = (size - 4) / (radius * 2.0f);
	std::vector<UnsignedByte> mask(size * size);
	for (const Circle& circle : circles)
	{
		const Real x = (circle.center.x - center.x) * pixelScale + (size - 1) * 0.5f;
		const Real y = (center.y - circle.center.y) * pixelScale + (size - 1) * 0.5f;
		const Real stampRadius = circle.radius * stampExtentScale * pixelScale;
		stampDecalMask(rank, mask, size, x, y, stampRadius);
		stampDecalMask(outline, mask, size, x, y, stampRadius);
	}

	std::vector<UnsignedInt> pixels(size * size, 0xffffff);
	const Int edge = TheGlobalData->m_useSimpleMergeDecals ? 2 : 1;
	for (Int y = edge; y < size - edge; ++y)
		for (Int x = edge; x < size - edge; ++x)
		{
			const Int i = y * size + x;
			const auto inside = std::min({mask[i], mask[i - edge], mask[i + edge],
				mask[i - edge * size], mask[i + edge * size]});
			pixels[i] |= static_cast<UnsignedInt>(mask[i] - inside) << 24;
		}
	projection.setComposited(center, size / pixelScale, static_cast<Int>(opacity * 255), tint, std::move(pixels), size);
	return TRUE;
}

Bool drawDragPreview(Drawable* draw, void* userData)
{
	if (isVisibleUnit(draw) && draw->getObject()->isLocallyControlled() &&
		!HordeContain::get(draw->getObject()) && (CanSelectDrawable(draw, FALSE) ||
			HordeContain::getAnchor(draw->getObject())))
		drawUnitCircle(*static_cast<View*>(userData), *draw, TRUE);
	return TRUE;
}

}

Real RetailWorldUI::remainingLifetime(const Object& object)
{
#if !RTS_GENERALS
	if (RetailFileLayers::enabled() && object.isSelectable() &&
		!object.isKindOf(KINDOF_MINE) && !object.isKindOf(KINDOF_DEPLOYED_MINE))
	{
		static const NameKeyType lifetimeKey = NAMEKEY("LifetimeUpdate");
		const auto* lifetime = static_cast<const LifetimeUpdate*>(object.findUpdateModule(lifetimeKey));
		const UnsignedInt now = TheGameLogic->getFrame();
		if (lifetime && lifetime->getLifetimeFrames() > 0 && lifetime->getDieFrame() > now)
		{
			if (!object.isKindOf(KINDOF_SUMMONED))
			{
				AsciiString name = object.getTemplate()->getName();
				name.toLower();
				if (std::string_view(name.str()).find("summoned") == std::string_view::npos)
					return 0.0f;
			}
			return std::min(1.0f, static_cast<Real>(lifetime->getDieFrame() - now) / lifetime->getLifetimeFrames());
		}
	}
#else
	(void)object;
#endif
	return 0.0f;
}

void RetailWorldUI::drawLifetimeBar(Int x, Int y, Int width, Int height, Real remaining)
{
	TheDisplay->drawFillRect(x - 1, y - 1, width + 2, height + 2, GameMakeColor(0, 0, 0, 230));
	const Int filled = static_cast<Int>(width * remaining);
	if (filled > 0)
		TheDisplay->drawFillRect(x, y, filled, height, GameMakeColor(120, 192, 245, 255));
}

Real RetailWorldUI::healthBarFraction(const Object& object)
{
	const BodyModuleInterface* body = object.getBodyModule();
	return body && body->getMaxHealth() > 0.0f
		? std::clamp(body->getHealth() / body->getMaxHealth(), 0.0f, 1.0f) : 0.0f;
}

Bool RetailWorldUI::showAllHealthBars = FALSE;

void RetailWorldUI::drawUnitStatus(Drawable& drawable)
{
	Object* obj = drawable.getObject();
	if (!obj || obj->isEffectivelyDead() || !obj->isLogicallyVisible() ||
		drawable.isDrawableEffectivelyHidden() || drawable.getFullyObscuredByShroud() ||
		obj->isKindOf(KINDOF_IGNORED_IN_GUI) || obj->isKindOf(KINDOF_EXPANSION_PAD))
		return;

	const Object* anchor = HordeContain::getAnchor(obj);
	const Drawable* group = anchor ? anchor->getDrawable() : &drawable;
	if (!group)
		return;
	const DrawableID hover = TheInGameUI->getMousedOverDrawableID();
	const Bool showBar = showAllHealthBars || (TheGlobalData->m_showObjectHealth &&
		(group->isSelected() || drawable.getID() == hover));
	const Object& rankObject = anchor ? *anchor : *obj;
	const ExperienceTracker* tracker = rankObject.getExperienceTracker();
	const Int rank = tracker ? tracker->getRank() : 1;
	const Bool showRank = rank > 1 && (!anchor || drawsHordeRank(*HordeContain::get(anchor), *obj)) &&
		TheGlobalData->m_veterancyPipDrawFilter.matchesObject(nullptr, &rankObject) &&
		(tracker->getRetailThreshold() > 1 || ExperienceLevelStore::nextThreshold(&rankObject, tracker->getRetailThreshold()) > 0);
	const Real lifetime = (group->isSelected() || drawable.getID() == hover) && obj->isLocallyControlled()
		? remainingLifetime(anchor ? *anchor : *obj) : 0.0f;
	if (!showBar && !showRank && lifetime <= 0.0f)
		return;

	Coord3D position = *obj->getPosition();
	const auto& data = obj->getTemplate()->getRotWKObjectData();
	Real top = data.primaryGeometry.usedForHealthBox ?
		data.primaryGeometry.offset.z + obj->getGeometryInfo().getMaxHeightAbovePosition() : 0.0f;
	for (const auto& geometry : data.additionalGeometries)
		if (geometry.details.active && geometry.details.usedForHealthBox)
			top = std::max(top, geometry.details.offset.z + geometry.shape.getMaxHeightAbovePosition());
	position.z += top + data.healthBoxHeightOffset;
	ICoord2D screen;
	if (!TheTacticalView->worldToScreen(&position, &screen))
		return;

	const Real scale = TheDisplay->getHeight() / 720.0f;
	const Bool structure = obj->isKindOf(KINDOF_STRUCTURE);
	const Bool building = obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	const Real structureScale = building ? 3.2f : 4.1f;
	const Real relativeWidth = structure ? std::clamp(obj->getGeometryInfo().getMajorRadius() * structureScale, 60.0f, 216.0f) :
		(anchor ? 42.0f : 43.0f);
	const Int width = std::max(6, static_cast<Int>(relativeWidth * scale * std::clamp(data.healthBoxScale, 0.25f, 4.0f)));
	const Int edge = std::max(1, static_cast<Int>(scale + 0.25f));
	const Int height = std::max(4 * edge + 3, static_cast<Int>(7 * scale + 0.5f));
	const Int clearance = static_cast<Int>((structure ? 11.0f : 10.0f) * scale + 0.5f);
	const Int barTop = screen.y - clearance - height / 2;
	const Real health = showBar ? healthBarFraction(*obj) : 0.0f;
	if (health > 0.0f)
	{
		const Real fraction = building ? std::clamp(obj->getConstructionPercent() * 0.01f, 0.0f, 1.0f) : health;
		const Int x = screen.x - width / 2;
		const Int y = barTop;
		const Bool healthy = !building && health > TheGlobalData->m_unitDamagedThresh;
		const Color fill = building ? GameMakeColor(97, 209, 244, 255) :
			health > TheGlobalData->m_unitReallyDamagedThresh ? GameMakeColor(239, 196, 84, 255) : GameMakeColor(220, 76, 36, 255);
		TheDisplay->drawFillRect(x - edge, y - edge, width + 2 * edge, height + 2 * edge, GameMakeColor(0, 0, 0, 128));
		TheDisplay->drawFillRect(x, y, width, height, GameMakeColor(186, 146, 82, 255));
		TheDisplay->drawFillRect(x + edge, y + edge, width - 2 * edge, height - 2 * edge, GameMakeColor(0, 0, 0, 255));
		const Int fillWidth = static_cast<Int>(std::max(0, width - 4 * edge) * fraction);
		const Int fillX = x + 2 * edge;
		const Int fillY = y + 2 * edge;
		const Int fillHeight = height - 4 * edge;
		const Int shadeHeight = fillHeight / 3;
		if (fillWidth > 0 && healthy)
		{
			TheDisplay->drawFillRect(fillX, fillY, fillWidth, shadeHeight, GameMakeColor(12, 156, 36, 255));
			TheDisplay->drawFillRect(fillX, fillY + shadeHeight, fillWidth, fillHeight - 2 * shadeHeight, GameMakeColor(221, 245, 142, 255));
			TheDisplay->drawFillRect(fillX, fillY + fillHeight - shadeHeight, fillWidth, shadeHeight, GameMakeColor(5, 113, 22, 255));
		}
		else if (fillWidth > 0)
			TheDisplay->drawFillRect(fillX, fillY, fillWidth, fillHeight, fill);
	}
	if (lifetime > 0.0f)
		drawLifetimeBar(screen.x - width / 2, barTop + height + 3 * edge, width, 2 * edge, lifetime);
	if (showRank)
		drawRank(rankObject, rank, screen.x, barTop);
}

void RetailWorldUI::updateSelection(std::map<DrawableID, WorldGroundDecal>& decals)
{
	std::set<DrawableID> active;
	const auto displaySelection = [&](Drawable* draw)
	{
		Object* object = draw->getObject();
		if (!object || object->isEffectivelyDead())
			return;
		Object* anchor = HordeContain::getAnchor(object);
		if (anchor)
		{
			object = anchor;
			draw = anchor->getDrawable();
			if (!draw)
				return;
		}
		const DrawableID id = draw->getID();
		if (active.count(id))
			return;
		const auto* decal = ExperienceLevelStore::findSelectionDecal(*object);
		if (decal && decal->style.compareNoCase("SHADOW_MERGE_DECAL") == 0)
		{
			std::vector<Circle> circles;
			const HordeContain* horde = HordeContain::get(object);
			if (horde)
			{
				for (const Object* member : *horde->getContainedItemsList())
				{
					Drawable* memberDraw = member->getDrawable();
					if (isVisibleUnit(memberDraw))
						circles.push_back(unitCircle(*memberDraw, TRUE));
					if (decal->maxSelectedUnits > 0 && circles.size() >= static_cast<size_t>(decal->maxSelectedUnits))
						break;
				}
			}
			else if (isVisibleUnit(draw))
				circles.push_back(unitCircle(*draw, FALSE));
			if (drawMergedSelection(circles, *decal, horde != nullptr, selectionTint(*object), decals[id]))
				active.insert(id);
		}
		else if (decal && decal->style.compareNoCase("SHADOW_ALPHA_DECAL") == 0 &&
			isVisibleSelectionDrawable(draw) && !object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
			ownedByLocalPlayer(*object) && decal->minRadius != 0.0f && decal->maxRadius != 0.0f)
		{
			const Real width = singleSelectionWidth(*decal);
			const UnsignedInt frame = TheGameClient->getFrame();
			const UnsignedInt throbFrame = frame > 0 ? frame - 1 : 0;
			decals[id].set(decal->texture, *draw->getPosition(), width, width,
				throbbingSelectionAlpha(*decal, throbFrame), selectionTint(*object));
			active.insert(id);
		}
	};
	for (Drawable* draw : *TheInGameUI->getAllSelectedDrawables())
		displaySelection(draw);
	std::erase_if(decals, [&](const auto& item) { return !active.count(item.first); });
}

void RetailWorldUI::drawDragSelection(View& view, IRegion2D region)
{
	view.iterateDrawablesInRegion(&region, drawDragPreview, &view);
}

void RetailWorldUI::drawOrder(View& view, const Coord3D& position, Bool attack, UnsignedInt age)
{
	const Int alpha = 255 - static_cast<Int>(std::min(age, 40u)) * 4;
	if (attack)
	{
		ICoord2D screen;
		if (!view.worldToScreen(&position, &screen))
			return;
		const Color red = GameMakeColor(255, 65, 70, alpha);
		for (Int x : {-1, 1})
			for (Int y : {-1, 1})
				TheDisplay->drawLine(screen.x + x * 12, screen.y + y * 12,
					screen.x + x * 6, screen.y + y * 6, 2.5f, red);
		return;
	}
	Circle circle = {position, 14.0f};
	if (age < 12)
	{
		const Color color = GameMakeColor(142, 255, 66, alpha);
		for (Int i = 0; i < 4; ++i)
		{
			const Real angle = (i + 0.5f) * (WWMATH_PI * 0.5f);
			const Coord3D tip = onCircle(circle, angle, -6.0f);
			groundLine(view, onCircle(circle, angle - 0.16f), tip, 2.0f, color);
			groundLine(view, onCircle(circle, angle + 0.16f), tip, 2.0f, color);
		}
		return;
	}
	const Color gold = GameMakeColor(255, 215, 88, alpha);
	for (Int i = 0; i < 32; ++i)
	{
		const Real start = i * (WWMATH_TWO_PI / 32);
		const Real end = (i + 1) * (WWMATH_TWO_PI / 32);
		groundLine(view, onCircle(circle, start), onCircle(circle, end), 1.0f, gold);
		if (i % 2 == 0)
		{
			const Real next = (i + 2) * (WWMATH_TWO_PI / 32);
			groundLine(view, onCircle(circle, start, i % 4 == 0 ? -3.0f : -10.0f),
				onCircle(circle, next, i % 4 == 0 ? -10.0f : -3.0f), 1.4f, gold);
		}
	}
}

Bool RetailWorldUI::getOrderPosition(const GameMessage& message, Coord3D& position)
{
	if (message.getArgumentCount() == 0)
		return FALSE;
	switch (message.getArgumentDataType(0))
	{
		case ARGUMENTDATATYPE_LOCATION:
			position = message.getArgument(0)->location;
			return TRUE;
		case ARGUMENTDATATYPE_OBJECTID:
		{
			const Object* target = TheGameLogic->findObjectByID(message.getArgument(0)->objectID);
			if (!target)
				return FALSE;
			position = *target->getPosition();
			position.z += std::max(3.0f, target->getGeometryInfo().getMaxHeightAbovePosition());
			return TRUE;
		}
		default:
			return FALSE;
	}
}

void RetailWorldUI::showPayout(const Object& source, Int amount, Bool bounty)
{
	if (!TheInGameUI || amount <= 0 || !source.isLogicallyVisible())
		return;

	Coord3D position = *source.getPosition();
	position.z += source.getGeometryInfo().getMaxHeightAbovePosition();
	UnicodeString text;
	text.format(L"+%d", amount);
	const Player* owner = source.getControllingPlayer();
	const Color color = bounty || !owner ? GameMakeColor(255, 255, 255, 255) : owner->getPlayerColor() | 0xFF000000;
	TheInGameUI->addFloatingText(text, &position, color);
}

void RetailWorldUI::drawTerrainClaims(View& view, const Player& player, const Object* site, Real siteRadius)
{
	std::vector<Circle> circles;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->getControllingPlayer() != &player || !object->isKindOf(KINDOF_STRUCTURE))
			continue;
		const Real radius = TerrainResourceBehavior::getActiveClaimRadius(*object);
		if (radius > 0.0f)
			circles.push_back({*object->getPosition(), radius});
	}
	if (site && siteRadius > 0.0f)
		circles.push_back({*site->getPosition(), siteRadius});
	drawMergedCircles(view, circles, player.getPlayerColor(), 130);
}

std::vector<RetailWorldUI::FormationPreviewStamp> RetailWorldUI::collectFormationPreviewStamps(
	const Coord3D& anchor, Real angle, Real dragLength, Int templateIndex)
{
	std::vector<FormationPreviewStamp> stamps;
#if !RTS_GENERALS
	if (!TheInGameUI || !TheThingFactory || !TheTerrainLogic || templateIndex < 0)
		return stamps;

	std::vector<Object*> units;
	for (Drawable* drawable : *TheInGameUI->getAllSelectedDrawables())
	{
		Object* object = drawable ? drawable->getObject() : nullptr;
		if (!object || !object->getAI() || object->isKindOf(KINDOF_IMMOBILE))
			continue;
		if (HordeContain::get(object->getContainedBy()))
			continue;
		units.push_back(object);
	}
	if (units.empty())
		return stamps;

	const FormationAssistant& assistant = FormationAssistant::get();
	const std::vector<FormationSlot> slots = assistant.layout(templateIndex, std::move(units), anchor, angle);
	if (slots.empty())
		return stamps;

	const auto pushStamp = [&](const AsciiString& texture, const Coord3D& position, Real width, Real height, Real stampAngle)
	{
		if (texture.isEmpty() || width <= 0.0f || height <= 0.0f)
			return;
		Coord3D ground = position;
		ground.z = TheTerrainLogic->getGroundHeight(ground.x, ground.y);
		stamps.push_back({texture, ground, width, height, stampAngle});
	};
	const auto findItemDecal = [](const ThingTemplate* definition) -> const ThingTemplate::FormationDecal*
	{
		if (!definition)
			return nullptr;
		const auto& data = definition->getRotWKObjectData();
		if (data.formationPreviewItemDecal.texture.isNotEmpty())
			return &data.formationPreviewItemDecal;
		return nullptr;
	};
	const auto findSingleDecal = [](const ThingTemplate* definition) -> const ThingTemplate::FormationDecal*
	{
		if (!definition)
			return nullptr;
		const auto& data = definition->getRotWKObjectData();
		if (data.formationPreviewItemDecal.texture.isNotEmpty())
			return &data.formationPreviewItemDecal;
		if (data.formationPreviewDecal.texture.isNotEmpty())
			return &data.formationPreviewDecal;
		return nullptr;
	};

	const Real decalAngle = angle - PI / 2.0f;
	const Real turnAngle = angle + PI / 2.0f;
	const Real turnCos = Cos(turnAngle);
	const Real turnSin = Sin(turnAngle);
	for (const FormationSlot& slot : slots)
	{
		const ThingTemplate* unitTemplate = slot.m_unit->getTemplate();
		const ThingTemplate* previewTemplate = nullptr;
		if (slot.m_definition >= 0 && static_cast<size_t>(slot.m_definition) < assistant.m_definitions.size())
		{
			const AsciiString& previewName = assistant.m_definitions[slot.m_definition].m_previewObject;
			if (previewName.isNotEmpty())
				previewTemplate = TheThingFactory->findTemplate(previewName);
		}
		if (!previewTemplate)
			previewTemplate = unitTemplate;

		const ThingTemplate::FormationDecal* unitItemDecal = findItemDecal(unitTemplate);
		const ThingTemplate::FormationDecal* previewItemDecal = findItemDecal(previewTemplate);
		if (slot.m_unit->isKindOf(KINDOF_HORDE) && (unitItemDecal || previewItemDecal))
		{
			const ThingTemplate::FormationDecal* itemDecal = unitItemDecal ? unitItemDecal : previewItemDecal;
			const HordeContain* horde = HordeContain::get(slot.m_unit);
			if (!horde)
				continue;
			const HordeContainModuleData* formation = horde->getActiveFormation();
			if (!formation)
				continue;
			const std::vector<HordeSlot>& hordeSlots = formation->m_layout.slots();
			const size_t memberCount = std::min<size_t>(horde->getContainCount(), hordeSlots.size());
			if (memberCount == 0)
				continue;
			const HordePoint center = horde->getFormationCenter();
			const Real avgX = center.x;
			const Real avgY = center.y;
			const Real width = static_cast<Real>(itemDecal->width);
			const Real height = static_cast<Real>(itemDecal->height);
			for (size_t i = 0; i < memberCount; ++i)
			{
				const Real deltaAcross = avgY - hordeSlots[i].position.y;
				const Real deltaBack = avgX - hordeSlots[i].position.x;
				const Coord3D memberPos = {
					slot.m_position.x + turnCos * deltaAcross - turnSin * deltaBack,
					slot.m_position.y + turnSin * deltaAcross + turnCos * deltaBack,
					slot.m_position.z
				};
				pushStamp(itemDecal->texture, memberPos, width, height, decalAngle);
			}
		}
		else
		{
			const ThingTemplate* targetTemplate = (unitTemplate
				&& unitTemplate->getRotWKObjectData().formationPreviewDecal.texture.isNotEmpty())
				? unitTemplate : previewTemplate;
			const ThingTemplate::FormationDecal* decal = findSingleDecal(targetTemplate);
			if (decal)
				pushStamp(decal->texture, slot.m_position, static_cast<Real>(decal->width),
					static_cast<Real>(decal->height), decalAngle);
		}
	}

	const ThingTemplate::FormationDecal* headDecal = assistant.m_facingArrowHeadTemplate.isNotEmpty()
		? findSingleDecal(TheThingFactory->findTemplate(assistant.m_facingArrowHeadTemplate)) : nullptr;
	const ThingTemplate::FormationDecal* bodyDecal = assistant.m_facingArrowBodyTemplate.isNotEmpty()
		? findSingleDecal(TheThingFactory->findTemplate(assistant.m_facingArrowBodyTemplate)) : nullptr;
	const ThingTemplate::FormationDecal* baseDecal = assistant.m_facingArrowBaseTemplate.isNotEmpty()
		? findSingleDecal(TheThingFactory->findTemplate(assistant.m_facingArrowBaseTemplate)) : nullptr;

	const Real fwdX = Cos(angle);
	const Real fwdY = Sin(angle);
	const Real sideX = -fwdY;
	const Real sideY = fwdX;
	const Real bodyWidth = bodyDecal ? static_cast<Real>(bodyDecal->width) : 0.0f;
	const Real bodyHeight = bodyDecal ? static_cast<Real>(bodyDecal->height) : 0.0f;
	const Real baseWidth = baseDecal ? static_cast<Real>(baseDecal->width) : 0.0f;
	const Real baseHeight = baseDecal ? static_cast<Real>(baseDecal->height) : 0.0f;
	const Real headWidth = headDecal ? static_cast<Real>(headDecal->width) : 0.0f;
	const Real headHeight = headDecal ? static_cast<Real>(headDecal->height) : 0.0f;

	const Real minHalfWidth = (bodyWidth + baseWidth) * 0.5f;
	const Real sideLength = std::max(dragLength, minHalfWidth);
	constexpr Real arrowOffset = 30.0f;
	constexpr Real wingInset = 10.0f;
	const Real bodyCenterDist = bodyHeight * 0.5f + arrowOffset;
	const Real headBaseDist = bodyHeight + arrowOffset;
	const Coord3D bodyPos = {
		anchor.x + fwdX * bodyCenterDist,
		anchor.y + fwdY * bodyCenterDist,
		anchor.z
	};

	if (bodyDecal)
	{
		const Real stretchedWidth = std::max(bodyWidth, 2.0f * sideLength - baseWidth);
		pushStamp(bodyDecal->texture, bodyPos, stretchedWidth, bodyHeight, decalAngle);
	}
	if (baseDecal)
	{
		const Real wingDist = std::max(0.0f, sideLength - wingInset);
		const Coord3D wingPositive = {
			bodyPos.x + sideX * wingDist,
			bodyPos.y + sideY * wingDist,
			anchor.z
		};
		const Coord3D wingNegative = {
			bodyPos.x - sideX * wingDist,
			bodyPos.y - sideY * wingDist,
			anchor.z
		};
		pushStamp(baseDecal->texture, wingPositive, baseWidth, baseHeight, angle + PI / 2.0f);
		pushStamp(baseDecal->texture, wingNegative, baseWidth, baseHeight, decalAngle);
	}
	if (headDecal)
	{
		const Real headDist = headHeight * 0.5f + headBaseDist;
		const Coord3D headPos = {
			anchor.x + fwdX * headDist,
			anchor.y + fwdY * headDist,
			anchor.z
		};
		pushStamp(headDecal->texture, headPos, headWidth, headHeight, decalAngle);
	}
#endif
	return stamps;
}

#if !RTS_GENERALS
namespace
{
void fadeReleasedFormationPreview(std::deque<WorldGroundDecal>& decals, RetailWorldUI::FormationRelease& release)
{
	const Real fadeFrames = BaseFps * 0.5f;
	const UnsignedInt now = TheGameClient ? TheGameClient->getFrame() : release.frame;
	const Real opacity = 1.0f - static_cast<Real>(now - release.frame) / fadeFrames;
	if (release.stamps.empty() || now < release.frame || opacity <= 0.0f)
	{
		release.stamps.clear();
		decals.clear();
		return;
	}
	const Int alpha = static_cast<Int>(255.0f * std::min(opacity, 1.0f));
	while (decals.size() < release.stamps.size())
		decals.emplace_back();
	while (decals.size() > release.stamps.size())
		decals.pop_back();
	for (size_t i = 0; i < release.stamps.size(); ++i)
	{
		const RetailWorldUI::FormationPreviewStamp& stamp = release.stamps[i];
		decals[i].set(stamp.texture, stamp.position, stamp.width, stamp.height, alpha, release.tint, FALSE, stamp.angle);
	}
}
}
#endif

void RetailWorldUI::updateFormationPreview(std::deque<WorldGroundDecal>& decals, FormationRelease& release)
{
#if !RTS_GENERALS
	if (!TheInGameUI || !ThePlayerList)
	{
		decals.clear();
		return;
	}
	const InGameUI::FormationDragPreview& preview = TheInGameUI->getFormationDragPreview();
	if (!preview.active || preview.templateIndex < 0)
	{
		fadeReleasedFormationPreview(decals, release);
		return;
	}
	const std::vector<FormationPreviewStamp> stamps = collectFormationPreviewStamps(
		preview.anchor, preview.angle, preview.dragLength, preview.templateIndex);
	if (stamps.empty())
	{
		release.stamps.clear();
		decals.clear();
		return;
	}
	const Player* localPlayer = ThePlayerList->getLocalPlayer();
	const Color tint = localPlayer ? (localPlayer->getPlayerColor() | 0xFF000000) : 0xFFFFFFFF;
	while (decals.size() < stamps.size())
		decals.emplace_back();
	for (size_t i = 0; i < stamps.size(); ++i)
	{
		const FormationPreviewStamp& stamp = stamps[i];
		decals[i].set(stamp.texture, stamp.position, stamp.width, stamp.height, 255, tint, FALSE, stamp.angle);
	}
	release.stamps = stamps;
	release.tint = tint;
	release.frame = TheGameClient ? TheGameClient->getFrame() : 0;
	while (decals.size() > stamps.size())
		decals.pop_back();
#else
	decals.clear();
#endif
}
