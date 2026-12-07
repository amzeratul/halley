#include "halley/graphics/text/text_renderer.h"
#include "halley/graphics/text/font.h"
#include "halley/graphics/painter.h"
#include "halley/graphics/material/material.h"
#include "halley/graphics/material/material_parameter.h"
#include "halley/support/assert.h"

#include "halley/graphics/text/unicode_data.h"
#include "halley/resources/resources.h"
#include "halley/text/i18n.h"

using namespace Halley;

TextRenderer::TextRenderer()
{
}

TextRenderer::TextRenderer(std::shared_ptr<const Font> font, const String& text, float size, Colour colour, float outline, Colour outlineColour)
	: text(text.getUTF32())
	, size(size)
	, outline(outline)
	, colour(colour)
	, outlineColour(outlineColour)
{
	setFont(std::move(font));
}

TextRenderer& TextRenderer::setPosition(Vector2f pos)
{
	if (position != pos) {
		position = pos;
		positionDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setFont(std::shared_ptr<const Font> v)
{
	if (font != v) {
		font = std::move(v);
		markLayoutDirty();

		if (font->isDistanceField()) {
			materialDirty = true;
		}
	}

	return *this;
}

TextRenderer& TextRenderer::setText(const String& text)
{
	bool modified = false;
	return setText(text, modified);
}

TextRenderer& TextRenderer::setText(const StringUTF32& text)
{
	bool modified = false;
	return setText(text, modified);
	
}

TextRenderer& TextRenderer::setText(const LocalisedString& text)
{
	bool modified = false;
	return setText(text, modified);
}

TextRenderer& TextRenderer::setText(const String& v, bool& modifiedOut)
{
	const auto newText = v.getUTF32();
	if (newText != text) {
		text = newText;
		markLayoutDirty();
		modifiedOut = true;
	} else {
		modifiedOut = false;
	}
	return *this;
}

TextRenderer& TextRenderer::setText(const StringUTF32& v, bool& modifiedOut)
{
	if (v != text) {
		text = v;
		markLayoutDirty();
		modifiedOut = true;
	} else {
		modifiedOut = false;
	}
	return *this;
}

TextRenderer& TextRenderer::setText(const LocalisedString& v, bool& modifiedOut)
{
	const auto newText = v.getString().getUTF32();
	if (newText != text) {
		text = newText;
		markLayoutDirty();
		modifiedOut = true;
	} else {
		modifiedOut = false;
	}
	return *this;
}

TextRenderer& TextRenderer::setSize(float v)
{
	if (size != v) {
		size = v;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setFontSize(float size)
{
	return setSize(size);
}

TextRenderer& TextRenderer::setColour(Colour v)
{
	if (colour != v) {
		colour = v;
		markSpritesDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setOutline(float v)
{
	if (outline != v) {
		outline = v;
		materialDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setOutline(float width, Colour colour)
{
	if (outline != width || outlineColour != colour) {
		outline = width;
		outlineColour = colour;
		materialDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setShadow(float distance, float smoothness, Colour colour)
{
	return setShadow(Vector2f(distance, distance), smoothness, colour);
}

TextRenderer& TextRenderer::setShadow(Vector2f distance, float smoothness, Colour colour)
{
	if (shadowDistance != distance || shadowSmoothness != smoothness || shadowColour != colour) {
		shadowDistance = distance;
		shadowSmoothness = smoothness;
		shadowColour = colour;
		materialDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setShadowColour(Colour colour)
{
	if (shadowColour != colour) {
		shadowColour = colour;
		materialDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setAlignment(float v)
{
	if (align != v) {
		align = v;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setOffset(Vector2f v)
{
	if (offset != v) {
		offset = v;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setClip(Rect4f c)
{
	clip = c;
	return *this;
}

TextRenderer& TextRenderer::setClip()
{
	clip.reset();
	return *this;
}

TextRenderer& TextRenderer::setSmoothness(float s)
{
	if (smoothness != s) {
		smoothness = s;
		materialDirty = true;
	}
	return *this;
}

TextRenderer& TextRenderer::setPixelOffset(Vector2f offset)
{
	if (pixelOffset != offset) {
		pixelOffset = offset;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setColourOverride(Vector<ColourOverride> colOverride)
{
	if (colourOverrides != colOverride) {
		colourOverrides = std::move(colOverride);
		markSpritesDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setFontOverride(Vector<FontOverride> fontOverride)
{
	if (fontOverrides != fontOverride) {
		fontOverrides = std::move(fontOverride);
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setFontSizeOverride(Vector<FontSizeOverride> fontSizeOverride)
{
	if (fontSizeOverrides != fontSizeOverride) {
		fontSizeOverrides = std::move(fontSizeOverride);
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setLineSpacing(float spacing)
{
	if (lineSpacing != spacing) {
		lineSpacing = spacing;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setAlpha(float alpha)
{
	const auto c = colour.withAlpha(alpha);
	if (colour != c) {
		colour = c;
		markSpritesDirty();
	}

	const auto oc = outlineColour.withAlpha(alpha);
	if (outlineColour != oc) {
		outlineColour = oc;
		materialDirty = true;
	}

	return *this;
}

TextRenderer& TextRenderer::setScale(float scale)
{
	return setScale(Vector2f(scale, scale));
}

TextRenderer& TextRenderer::setScale(Vector2f scale)
{
	if (this->scale != scale) {
		this->scale = scale;
		markLayoutDirty();
	}
	return *this;
}

TextRenderer& TextRenderer::setAngle(Angle1f angle)
{
	if (this->angle != angle) {
		this->angle = angle;
		markLayoutDirty();
	}
	return *this;
}

void TextRenderer::refresh()
{
	markLayoutDirty();
	materialDirty = true;
	positionDirty = true;
}

TextRenderer& TextRenderer::setOutlineColour(Colour v)
{
	if (outlineColour != v) {
		outlineColour = v;
		materialDirty = true;
	}
	return *this;
}

TextRenderer TextRenderer::clone() const
{
	return *this;
}

void TextRenderer::generateLayoutIfNeeded() const
{
	if (!font) {
		return;
	}

	if (layoutDirty || positionDirty) {
		generateLayout(text, &layoutCache, extents);
		hasExtents = true;
		positionDirty = false;
		layoutDirty = false;
		glyphsDirty = true;
	}
}

void TextRenderer::generateGlyphsIfNeeded() const
{
	if (!font) {
		return;
	}

	const bool hasMaterialOverride = font->isDistanceField();
	if (hasMaterialOverride && materialDirty) {
		updateMaterials();
		materialDirty = false;
	}

	if (glyphsDirty) {
		generateSprites(spritesCache, layoutCache);
		glyphsDirty = false;
	}
}

void TextRenderer::generateSprites() const
{
	generateLayoutIfNeeded();
	generateGlyphsIfNeeded();
}

template <typename T>
void TextRenderer::doGenerateLayout(std::basic_string_view<T> text, Vector<GlyphLayout>* layouts, Vector2f& extents) const {
	const bool floorEnabled = font->shouldFloorGlyphPosition();
	const auto floorAlign = [floorEnabled] (Vector2f a) { return floorEnabled ? a.floor() : a; };

	Vector2f lineStartPos;

	size_t firstIdxInCurLine = 0;
	Vector2f curLineOffset;
	float curLineHeight = 0;
	float curAscender = 0;

	if (layouts) {
		layouts->resize(String::getUTF32Len(text));
	}

	const Font::Glyph* lastGlyph = nullptr;
	const Font* lastFont = nullptr;

	auto curFont = TextOverrideCursor(font, fontOverrides.const_span());
	auto curFontSize = TextOverrideCursor(size, fontSizeOverrides.const_span());

	float minX = std::numeric_limits<float>::max();
	float maxX = -std::numeric_limits<float>::max();
	float height = 0;
	bool gotExtents = false;

	// Go through every character
	const size_t n = text.size();
	size_t i = 0;
	for (size_t idx = 0; idx < n; ) {
		const auto [c, stride] = String::extractNextCharacter(text.substr(idx));
		idx += stride;
		curFont.setPos(i);
		curFontSize.setPos(i);
		
		const auto& [glyph, fontForGlyph] = curFont->getGlyph(c);
		const auto curScale = getScale(fontForGlyph, *curFontSize);

		const Vector2f kerning = lastGlyph && lastFont == &fontForGlyph ? lastGlyph->getKerning(c) : Vector2f();
		const Vector2f cursorPos = lineStartPos + curLineOffset + pixelOffset;
		const Vector2f glyphPos = cursorPos + (kerning + glyph.horizontalBearing.flipVertical()) * curScale;
		const float advance = (glyph.advance.x + kerning.x) * curScale.x;

		if (layouts) {
			auto& layout = (*layouts)[i];
			layout.pos = glyphPos;
			layout.penPos = cursorPos;
			layout.advanceX = advance;
			layout.ascender = curAscender;
		}

		if (c != '\n') {
			curLineOffset.x += advance;
		}
		curLineHeight = std::max(curLineHeight, getLineHeight(fontForGlyph, *curFontSize, false));
		curAscender = std::max(curAscender, fontForGlyph.getAscenderDistance() * curScale.y);

		if (c != ' ' && c != '\n') {
			minX = std::min(minX, glyphPos.x);
			maxX = std::max(maxX, curLineOffset.x);
			gotExtents = true;
		}

		lastGlyph = &glyph;
		lastFont = &fontForGlyph;

		auto lineBreak = [&] (bool finalBreak) {
			// Line break, update previous characters!
			if (layouts) {
				const Vector2f lineOffset = floorAlign(position + Vector2f(0, curAscender) - curLineOffset * align);
				for (size_t j = firstIdxInCurLine; j <= i; j++) {
					auto& layout = (*layouts)[j];
					layout.pos += lineOffset;
					layout.lineStartY = lineStartPos.y;
					layout.lineEndY = lineStartPos.y + curLineHeight;
				}
			}

			// Move pen
			lineStartPos.y += curLineHeight + lineSpacing;
			height += curLineHeight + (finalBreak ? 0.0f : lineSpacing);
			curLineHeight = 0;
			curAscender = 0;

			// Reset
			firstIdxInCurLine = i + 1;
			curLineOffset.x = 0;
		};

		if (c == '\n') {
			lineBreak(false);
		}
		if (i == n - 1) {
			lineBreak(true);
		}

		i++;
	}

	extents = Vector2f(gotExtents ? maxX : 0.0f, std::max(getLineHeight(*font, size, false), height));

	if (layouts) {
		const auto totalOffset = floorAlign(extents * offset);
		if (totalOffset != Vector2f(0, 0)) {
			for (auto& p : *layouts) {
				p.pos -= totalOffset;
			}
		}
	}
}

void TextRenderer::generateLayout(const StringUTF32& text, Vector<GlyphLayout>* layouts, Vector2f& extents) const
{
	doGenerateLayout(std::u32string_view(text), layouts, extents);
}

void TextRenderer::generateLayout(const String& text, Vector<GlyphLayout>* layouts, Vector2f& extents) const
{
	doGenerateLayout(std::string_view(text), layouts, extents);
}

void TextRenderer::generateSprites(Vector<Sprite>& sprites, const Vector<GlyphLayout>& layouts) const
{
	const bool hasMaterialOverride = font->isDistanceField();

	size_t spritesInserted = 0;

	sprites.resize(getGlyphCount(text));

	auto curCol = TextOverrideCursor(colour, colourOverrides.const_span());
	auto curFont = TextOverrideCursor(font, fontOverrides.const_span());
	auto curFontSize = TextOverrideCursor(size, fontSizeOverrides.const_span());

	const size_t n = text.size();
	for (size_t i = 0; i < n; i++) {
		const char32_t c = text[i];
		curCol.setPos(i);
		curFont.setPos(i);
		curFontSize.setPos(i);
		
		if (c != '\n') {
			const auto& [glyph, fontForGlyph] = curFont->getGlyph(c);
			const auto curScale = getScale(fontForGlyph, *curFontSize);

			const Vector2f glyphPos = layouts[i].pos;
			const Vector2f renderPos = (glyphPos - position).rotate(angle) + position;
			
			sprites.at(spritesInserted++) = Sprite()
				.setMaterial(hasMaterialOverride ? getMaterial(fontForGlyph) : fontForGlyph.getMaterial())
				.setSize(glyph.size)
				.setTexRect(glyph.area)
				.setPos(renderPos)
				.setScale(curScale)
				.setColour(curCol.getCurValue())
				.setAlpha(colour.a)
				.setRotation(angle);
		}
	}
}

void TextRenderer::draw(Painter& painter, const std::optional<Rect4f>& extClip) const
{
	if (colour.a < 0.00001f) {
		return;
	}

	generateSprites();

	if (spriteFilter) {
		// We don't know what the user will do with glyphs, so mark them as dirty
		spriteFilter(gsl::span<Sprite>(spritesCache.data(), spritesCache.size()), *this);
		markSpritesDirty();
		positionDirty = true;
	}

	const std::optional<Rect4f> myClip = clip ? clip.value() + position : std::optional<Rect4f>();
	const auto finalClip = Rect4f::optionalIntersect(myClip, extClip);
	if (finalClip) {
		painter.setRelativeClip(finalClip.value());
	}
	
	Sprite::drawMixedMaterials(spritesCache.data(), spritesCache.size(), painter, false);

	if (finalClip) {
		painter.setClip();
	}

	//painter.drawRect(getAABB(), 0.5f, Colour4f(0, 1, 0));
}

void TextRenderer::setSpriteFilter(SpriteFilter f)
{
	spriteFilter = std::move(f);
}

Vector2f TextRenderer::getExtents() const
{
	if (hasExtents) {
		return extents;
	}

	if (!font) {
		hasExtents = true;
		extents = {};
		return {};
	}

	extents = getExtents(text);
	hasExtents = true;
	return extents;
}

Vector2f TextRenderer::getExtents(const String& str) const
{
	if (!font) {
		return {};
	}

	Vector2f result;
	generateLayout(str, nullptr, result);
	return result;
}

Vector2f TextRenderer::getExtents(const StringUTF32& str) const
{
	if (!font) {
		return {};
	}

	Vector2f result;
	generateLayout(str, nullptr, result);
	return result;
}

Vector2f TextRenderer::getCharacterPosition(size_t idx) const
{
	if (text.empty()) {
		return {};
	}
	generateLayoutIfNeeded();

	if (idx >= layoutCache.size()) {
		return layoutCache.back().penPos + Vector2f(layoutCache.back().advanceX, 0);
	}
	return layoutCache[idx].penPos;
}

size_t TextRenderer::getCharacterAt(const Vector2f& targetPos) const
{
	generateLayoutIfNeeded();

	float bestDist = std::numeric_limits<float>::max();
	size_t bestResult = text.size();

	bool lineFound = false;

	if (layoutCache.empty() || targetPos.y < layoutCache[0].lineStartY) {
		return 0;
	}

	for (size_t i = 0; i < text.size(); ++i) {
		const auto& layout = layoutCache[i];
		const bool inThisLine = layout.lineStartY <= targetPos.y && targetPos.y < layout.lineEndY;

		if (layout.lineStartY > targetPos.y) {
			break;
		}

		if (!lineFound && inThisLine) {
			lineFound = true;
			const auto dist = std::abs(targetPos.x - layout.penPos.x);
			if (dist < bestDist) {
				bestDist = dist;
				bestResult = i;
			}
		}

		// Don't else, we want to run both checks for the first character in the target line
		if (lineFound) {
			const auto pos = layout;
			const auto dist = std::abs(targetPos.x - (pos.penPos.x + pos.advanceX));
			if (dist < bestDist) {
				bestDist = dist;
				bestResult = i + 1;
			}
		}
	}

	return bestResult;
}

TextRenderer::SplitParams::SplitParams(float maxWidth, gsl::span<const FontOverride> fontOverrides, gsl::span<const FontSizeOverride> fontSizeOverrides, gsl::span<ColourOverride> colourOverrides)
	: maxWidth(maxWidth)
	, fontOverrides(fontOverrides)
	, fontSizeOverrides(fontSizeOverrides)
	, colourOverrides(colourOverrides)
{
}

StringUTF32 TextRenderer::split(float maxWidth) const
{
	return split(text, SplitParams{ maxWidth, fontOverrides, fontSizeOverrides, {} });
}

StringUTF32 TextRenderer::split(const String& str, float maxWidth, gsl::span<ColourOverride> colourOverrides) const
{
	return split(str.getUTF32(), SplitParams{ maxWidth, fontOverrides, fontSizeOverrides, colourOverrides });
}

StringUTF32 TextRenderer::split(std::u32string_view str, float maxWidth, gsl::span<const FontOverride> fontOverrides, gsl::span<const FontSizeOverride> fontSizeOverrides, gsl::span<ColourOverride> colourOverrides) const
{
	return split(str, SplitParams{ maxWidth, fontOverrides, fontSizeOverrides, colourOverrides });
}

StringUTF32 TextRenderer::split(std::u32string_view str, const SplitParams& params) const
{
	Vector<SplitResult> outcome;
	calculateTextSplit(outcome, str, params);

	size_t sizeRequired = str.size();
	for (const auto& r: outcome) {
		// Watch out for unsigned, don't blindly combine
		sizeRequired += 1;
		sizeRequired -= r.toConsume;
	}

	// This could probably be faster
	StringUTF32 result;
	result.reserve(sizeRequired);
	size_t srcPos = 0;
	for (const auto& r: outcome) {
		result += str.substr(srcPos, r.pos - srcPos - r.toConsume);
		result += static_cast<char32_t>('\n');
		srcPos = r.pos;
	}
	result += str.substr(srcPos);

	// Update colour overrides
	if (!outcome.empty()) {
		int64_t offset = 0;
		size_t i = 0;
		for (auto& col : params.colourOverrides) {
			while (i < outcome.size() && col.first >= outcome[i].pos) {
				offset += 1 - static_cast<int64_t>(outcome[i].toConsume);
				++i;
			}
			col.first = static_cast<uint64_t>(static_cast<int64_t>(col.first) + offset);
		}
	}

	return result;
}

void TextRenderer::calculateTextSplit(Vector<SplitResult>& output, std::u32string_view str, const SplitParams& params) const
{
	const Font::Glyph* lastGlyph = nullptr;
	const Font* lastFont = nullptr;

	auto curFont = TextOverrideCursor(font, params.fontOverrides);
	auto curFontSize = TextOverrideCursor(size, params.fontSizeOverrides);

	// OK, this whole decaying priority thing warrants an explanation
	// Some line break characters, like spaces, are higher priority and we prefer breaking there, so they're higher priority
	// However, for languages such as Japanese and Chinese, it's perfectly reasonable to split between ideograms, and there's few, if any, spaces
	// Therefore, a single space can void all subsequent line break opportunities and make it look terrible
	// To account for this, regular line break opportunities are higher priority, but decay to the same priority as ideograms after some time (currently, 8 characters)
	// This means that it will still try breaking on spaces, but after a little while, it'll drop the distinction

	struct SplitPoint {
		SplitResult result;
		int priority = -1;
		std::optional<int> decayPriority;
		float width = 0;
	};
	std::optional<SplitPoint> bestSplitPoint;
	std::optional<SplitPoint> bestDecayingSplitPoint;
	bool splittingSpaces = false;

	auto lineBreaker = UnicodeLineBreaker(font->getUnicodeData());
	float curLineWidth = 0;
	float curLineSpaceWidth = 0;

	auto getBestSplitPoint = [] (size_t pos, const std::optional<SplitPoint>& a, const std::optional<SplitPoint>& b) -> std::optional<SplitPoint>
	{
		if (a && b) {
			const auto aPri = a->priority;
			const auto bPri = pos > b->result.pos + 8 ? *b->decayPriority : b->priority;

			if (aPri > bPri) {
				return a;
			} else if (bPri > aPri) {
				return b;
			}
			
			if (aPri == bPri) {
				return a->result.pos > b->result.pos ? a : b;
			} else {
				return aPri > bPri ? a : b;
			}
		}
		return a ? a : b;
	};

	auto trySplit = [&] (size_t pos, bool force)
	{
		const std::optional<SplitPoint>& split = getBestSplitPoint(pos, bestSplitPoint, bestDecayingSplitPoint);

		if (split && !splittingSpaces && (curLineWidth > params.maxWidth + 0.5f || force)) {
			output += split->result;
			curLineWidth = std::max(curLineWidth - split->width, 0.0f);
			curLineSpaceWidth = 0;
			bestSplitPoint = {};
			bestDecayingSplitPoint = {};
		}
	};

	auto onBreakResult = [&](size_t pos, UnicodeLineBreaker::Result result)
	{
		const auto toConsume = result.consumeSpace ? (bestSplitPoint ? bestSplitPoint->result.toConsume : 0) + 1 : 0;

		// NB: this assumes that there is only one decay priority type

		if (result.decayPriority) {
			if (!bestDecayingSplitPoint || result.priority >= bestDecayingSplitPoint->priority) {
				bestDecayingSplitPoint = SplitPoint{ SplitResult{ static_cast<uint32_t>(pos + 1), toConsume }, result.priority, result.decayPriority, curLineWidth };
				splittingSpaces = result.hasMoreSpaces;
			}
		} else {
			if (!bestSplitPoint || result.priority >= bestSplitPoint->priority) {
				bestSplitPoint = SplitPoint{ SplitResult{ static_cast<uint32_t>(pos + 1), toConsume }, result.priority, result.decayPriority, curLineWidth };
				splittingSpaces = result.hasMoreSpaces;
			}
		}
	};

	for (size_t i = 0; i < str.size(); ++i) {
		const char32_t cur = str[i];
		const char32_t next = i + 1 < str.size() ? str[i + 1] : 0;

		curFont.setPos(i);
		curFontSize.setPos(i);
		const auto& [glyph, f] = curFont->getGlyph(cur);
		const auto kerning = lastFont == &f && lastGlyph ? lastGlyph->getKerning(cur) : Vector2f();
		lastFont = &f;
		lastGlyph = &glyph;

		const auto breakResult = lineBreaker.feedCharacter(cur, next);
		const float width = (glyph.advance.x + kerning.x) * getScale(f, *curFontSize).x;

		if (breakResult.consumeSpace) {
			// Spaces can go over the edge
			curLineSpaceWidth += width;
			onBreakResult(i, breakResult);
			trySplit(i, breakResult.forceBreak);
		} else {
			// For everything else, try splitting before accepting new break point
			curLineWidth += width + curLineSpaceWidth;
			curLineSpaceWidth = 0;
			trySplit(i, breakResult.forceBreak);
			onBreakResult(i, breakResult);
		}
	}
}

Vector2f TextRenderer::getPosition() const
{
	return position;
}

String TextRenderer::getText() const
{
	return String(text);
}

const StringUTF32& TextRenderer::getTextUTF32() const
{
	return text;
}

Colour TextRenderer::getColour() const
{
	return colour;
}

float TextRenderer::getOutline() const
{
	return outline;
}

Colour TextRenderer::getOutlineColour() const
{
	return outlineColour;
}

Colour TextRenderer::getShadowColour() const
{
	return shadowColour;
}

float TextRenderer::getSmoothness() const
{
	return smoothness;
}

std::optional<Rect4f> TextRenderer::getClip() const
{
	return clip;
}

float TextRenderer::getLineHeight(bool includeSpacing) const
{
	return font ? getLineHeight(*font, size, includeSpacing) : 1.0f;
}

float TextRenderer::getLineHeight(const Font& font, float size, bool includeSpacing) const
{
	return roundf(font.getHeight() * getScale(font, size).y + (includeSpacing ? lineSpacing : 0));
}

float TextRenderer::getAlignment() const
{
	return align;
}

float TextRenderer::getFontSize() const
{
	return size;
}

Angle1f TextRenderer::getAngle() const
{
	return angle;
}

bool TextRenderer::empty() const
{
	return text.empty();
}

Rect4f TextRenderer::getAABB() const
{
	const auto pos = getPosition();
	const auto size = getExtents();
	return pos + Rect4f(Vector2f(), size).rotate(angle) - size * offset;
}

bool TextRenderer::isCompatibleWith(const TextRenderer& other) const
{
	if (!font || !other.font) {
		// At least one won't draw, so no incompatibility
		return true;
	}
	return getMaterial(*font)->isCompatibleWith(*other.getMaterial(*other.font));
}

Vector2f TextRenderer::getScale(const Font& font) const
{
	return getScale(font, size);
}

Vector2f TextRenderer::getScale(const Font& f, float size) const
{
	const bool usingReplacement = &f != font.get();
	return size / f.getSizePoints() * (usingReplacement ? font->getReplacementScale() : 1.0f) * scale;
}

void TextRenderer::markLayoutDirty() const
{
	layoutDirty = true;
	hasExtents = false;
}

void TextRenderer::markSpritesDirty() const
{
	glyphsDirty = true;
}

size_t TextRenderer::getGlyphCount(const StringUTF32& text)
{
	size_t nGlyphs = 0;
	const auto n = text.size();
	for (size_t i = 0; i < n; i++) {
		if (text[i] != '\n') {
			++nGlyphs;
		}
	}
	return nGlyphs;
}

const std::shared_ptr<Material>& TextRenderer::getMaterial(const Font& font) const
{
	if (const auto iter = materials.find(&font); iter != materials.end()) {
		return iter->second;
	} else {
		auto material = font.getMaterial()->clone();
		updateMaterial(*material, font);
		materials[&font] = std::move(material);
		return materials.at(&font);
	}
}

void TextRenderer::updateMaterial(Material& material, const Font& font) const
{
	const float smoothRadius = font.getSmoothRadius();
	const Vector2f smoothPerTexUnit = Vector2f(font.getImageSize()) / (2.0f * smoothRadius);
	const float lowSmooth = std::min(smoothPerTexUnit.x, smoothPerTexUnit.y);

	const auto fontScale = getScale(font);
	
	const float smooth = smoothness * lowSmooth;
	const float shadowSmooth = shadowSmoothness * lowSmooth;
	const Vector2f outlineSize = outline * scale / smoothRadius / fontScale;

	material
		.set("u_smoothness", smooth)
		.set("u_outline", std::max(outlineSize.x, outlineSize.y))
		.set("u_shadowDistance", shadowDistance)
		.set("u_shadowSmoothness", shadowSmooth)
		.set("u_outlineColour", outlineColour)
		.set("u_shadowColour", shadowColour);

	material.setPassEnabled(0, shadowColour.a > 0.001f);
	material.setPassEnabled(1, outlineColour.a > 0.001f && outline > 0.0001f);
}

void TextRenderer::updateMaterialForFont(const Font& font) const
{
	auto material = getMaterial(font);
	updateMaterial(*material, font);
}

void TextRenderer::updateMaterials() const
{
	for (auto& m: materials) {
		updateMaterial(*m.second, *m.first);
	}
}

ColourStringBuilder::ColourStringBuilder(bool replaceEmptyWithQuotes)
	: replaceEmptyWithQuotes(replaceEmptyWithQuotes)
{
}

void ColourStringBuilder::append(std::string_view text, std::optional<Colour4f> col)
{
	if ((colours.empty() && col) || (!colours.empty() && col != colours.back().second)) {
		colours.emplace_back(len, col);	
	}
	if (text.empty() && replaceEmptyWithQuotes) {
		len += 2;
		strings.push_back("\"\"");
	} else {
		len += String::getUTF32Len(text);
		strings.emplace_back(text);
	}
}

std::pair<String, Vector<ColourOverride>> ColourStringBuilder::moveResults()
{
	String result;
	result.cppStr().reserve(len + 1);
	for (auto& s: strings) {
		result += s;
	}
	strings.clear();
	len = 0;
	return { std::move(result), std::move(colours) };
}

ConfigNode ConfigNodeSerializer<TextRenderer>::serialize(const TextRenderer& text, const EntitySerializationContext& context)
{
	// TODO
	ConfigNode node;
	return node;
}

void ConfigNodeSerializer<TextRenderer>::deserialize(const EntitySerializationContext& context, const ConfigNode& node, TextRenderer& target)
{
	target.setFont(context.resources->get<Font>(node["font"].asString("Ubuntu Bold")));

	if (node.hasKey("text")) {
		target.setText(node["text"].asString());
	}
	if (node.hasKey("size")) {
		target.setSize(node["size"].asFloat());
	}
	if (node.hasKey("outline")) {
		target.setOutline(node["outline"].asFloat());
	}
	if (node.hasKey("colour")) {
		target.setColour(Colour4f::fromString(node["colour"].asString()));
	}
	if (node.hasKey("outlineColour")) {
		target.setOutlineColour(Colour4f::fromString(node["outlineColour"].asString()));
	}
	if (node.hasKey("shadowColour")) {
		target.setShadow(node["shadowDistance"].asVector2f({}), node["shadowSmoothness"].asFloat(1), Colour4f::fromString(node["shadowColour"].asString()));
	}
	if (node.hasKey("alignment")) {
		target.setAlignment(node["alignment"].asFloat());
	}
	if (node.hasKey("offset")) {
		target.setOffset(node["offset"].asVector2f());
	}
	if (node.hasKey("smoothness")) {
		target.setSmoothness(node["smoothness"].asFloat());
	}
}
