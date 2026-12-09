/*=========================================================================

                             >>> WonderGUI <<<

  This file is part of Tord Bärnfors' WonderGUI UI Toolkit and copyright
  Tord Bärnfors, Sweden [mail: first name AT barnfors DOT c_o_m].

                                -----------

  The WonderGUI UI Toolkit is free software; you can redistribute
  this file and/or modify it under the terms of the GNU General Public
  License as published by the Free Software Foundation; either
  version 2 of the License, or (at your option) any later version.

                                -----------

  The WonderGUI UI Toolkit is also available for use in commercial
  closed source projects under a separate license. Interested parties
  should contact Bärnfors Technology AB [www.barnfors.com] for details.

=========================================================================*/
#include <wax_c_font.h>
#include <wax_c_internal.h>
#include <wax_font.h>

#include <algorithm>
#include <cstring>

using namespace wax;

inline Font* getPtr(wax_obj obj) {
	return static_cast<Font*>(reinterpret_cast<Object*>(obj));
}

static_assert( sizeof(wax_shapedGlyph) == sizeof(ShapedGlyph), "wax_shapedGlyph must match ShapedGlyph" );
static_assert( sizeof(wax_fontFeature) == sizeof(FontFeature), "wax_fontFeature must match FontFeature" );

void wax_getFontMetrics(wax_obj font, wax_spx size, wax_fontMetrics * pMetrics)
{
	FontMetrics m = getPtr(font)->metrics(size);

	pMetrics->ascend				= m.ascend;
	pMetrics->descend				= m.descend;
	pMetrics->lineGap				= m.lineGap;
	pMetrics->maxAdvance			= m.maxAdvance;
	pMetrics->strikethroughPos		= m.strikethroughPos;
	pMetrics->strikethroughThickness= m.strikethroughThickness;
	pMetrics->underlinePos			= m.underlinePos;
	pMetrics->underlineThickness	= m.underlineThickness;
	pMetrics->whitespaceAdvance		= m.whitespaceAdvance;
}


wax_glyphId wax_getGlyphId(wax_obj font, uint32_t chr)
{
	return getPtr(font)->glyphId(chr);
}


wax_spx wax_getGlyphAdvance(wax_obj font, wax_glyphId glyph, wax_spx size)
{
	return getPtr(font)->advance(glyph, size);
}


wax_spx wax_getKerning(wax_obj font, wax_glyphId left, wax_glyphId right, wax_spx size)
{
	return getPtr(font)->kerning(left, right, size);
}


int wax_getGlyphBitmap(wax_obj font, wax_glyphId glyph, wax_spx size, wax_glyphBitmap * pBitmap)
{
	GlyphBitmap bitmap;
	bool bDraws = getPtr(font)->glyphBitmap(glyph, size, bitmap);

	pBitmap->bColor		= bitmap.bColor;
	pBitmap->bearingX	= bitmap.bearingX;
	pBitmap->bearingY	= bitmap.bearingY;
	pBitmap->rect		= * (wax_rectSPX*) &bitmap.rect;
	pBitmap->surface	= static_cast<Object*>(bitmap.pSurface.rawPtr());
	return bDraws;
}


static ShapeSpec toShapeSpec( const wax_shapeSpec * pSpec )
{
	ShapeSpec spec;
	spec.begin			= pSpec->begin;
	spec.bRightToLeft	= pSpec->bRightToLeft != 0;
	spec.end			= pSpec->end;
	spec.language		= pSpec->language;
	spec.nbFeatures		= pSpec->nbFeatures;
	spec.pFeatures		= reinterpret_cast<const FontFeature*>(pSpec->pFeatures);
	spec.script			= pSpec->script;
	spec.size			= pSpec->size;
	spec.text			= std::string_view( pSpec->text, pSpec->textLength );
	return spec;
}

static_assert( sizeof(wax_shapedGlyph) == sizeof(ShapedGlyph), "wax_shapedGlyph must match ShapedGlyph" );
static_assert( sizeof(wax_shapeCursor) == sizeof(ShapeCursor), "wax_shapeCursor must match ShapeCursor" );

int wax_shapeText(wax_obj font, const wax_shapeSpec * pSpec, int firstGlyph, wax_shapedGlyph * pGlyphs, int maxGlyphs, int * pTotalGlyphs)
{
	int total = 0;
	int nbGlyphs = getPtr(font)->shape( toShapeSpec(pSpec), firstGlyph, reinterpret_cast<ShapedGlyph*>(pGlyphs), maxGlyphs, total );
	if( pTotalGlyphs )
		* pTotalGlyphs = total;
	return nbGlyphs;
}


void wax_initShapeCursor(wax_shapeCursor * pCursor)
{
	* reinterpret_cast<ShapeCursor*>(pCursor) = ShapeCursor();
}


int wax_shapeWithFallback(wax_obj font, const wax_shapeSpec * pSpec, wax_shapeCursor * pCursor, wax_shapedGlyph * pGlyphs, int maxGlyphs, wax_glyphChunk * pChunk)
{
	ShapeCursor& cursor = * reinterpret_cast<ShapeCursor*>(pCursor);
	if( cursor.segmentBegin == 0 && cursor.segmentEnd == 0 && cursor.pFont == nullptr && cursor.segmentGlyphs == 0 )
		cursor = ShapeCursor();									// Zeroed by C code.

	GlyphChunk chunk;
	bool bMore = getPtr(font)->shapeWithFallback( toShapeSpec(pSpec), cursor, reinterpret_cast<ShapedGlyph*>(pGlyphs), maxGlyphs, chunk );

	pChunk->font		= static_cast<Object*>(chunk.pFont);
	pChunk->begin		= chunk.begin;
	pChunk->end			= chunk.end;
	pChunk->nbGlyphs	= chunk.nbGlyphs;
	return bMore;
}


int wax_nbGlyphs(wax_obj font)
{
	return getPtr(font)->nbGlyphs();
}


int wax_isMonospace(wax_obj font)
{
	return getPtr(font)->isMonospace();
}


int wax_isMonochrome(wax_obj font)
{
	return getPtr(font)->isMonochrome();
}


wax_obj wax_getBackupFont(wax_obj font)
{
	auto p = getPtr(font)->backupFont();
	return static_cast<Object*>(p.rawPtr());
}


wax_obj wax_createSurfaceFromGlyph(wax_obj font, wax_glyphId glyph, wax_spx size, const wax_surfaceBP* blueprint, wax_obj surfaceFactory)
{
	Surface::Blueprint bp;

	convertSurfaceBlueprint(&bp, blueprint);

	auto p = getPtr(font)->glyphAsSurface(glyph, size, bp, static_cast<SurfaceFactory*>(reinterpret_cast<Object*>(surfaceFactory)));
	if( !p )
		return nullptr;

	p->retain();
	return static_cast<Object*>(p.rawPtr());
}
