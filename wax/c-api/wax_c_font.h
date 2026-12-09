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
#ifndef WAX_C_FONT_DOT_H
#define WAX_C_FONT_DOT_H
#pragma once

#include <wax_c_types.h>
#include <wax_c_color.h>
#include <wax_c_surface.h>

#ifdef __cplusplus
extern "C" {
#endif

	//____ wax_glyphId __________________________________________________________

	typedef uint32_t wax_glyphId;					// Index of a glyph in its font, 0 for missing.

	//____ wax_fontMetrics ______________________________________________________

	typedef struct wax_fontMetrics_struct			// NOT BINARY EQUIVALENT!!!
	{
		wax_spx		ascend;
		wax_spx		descend;
		wax_spx		lineGap;
		wax_spx		maxAdvance;
		wax_spx		strikethroughPos;
		wax_spx		strikethroughThickness;
		wax_spx		underlinePos;
		wax_spx		underlineThickness;
		wax_spx		whitespaceAdvance;
	} wax_fontMetrics;

	//____ wax_glyphBitmap ______________________________________________________

	typedef struct wax_glyphBitmap_struct			// NOT BINARY EQUIVALENT!!!
	{
		int			bColor;
		wax_spx		bearingX;
		wax_spx		bearingY;
		wax_obj		surface;						// Not retained.
		wax_rectSPX	rect;
	} wax_glyphBitmap;

	//____ wax_fontFeature ______________________________________________________

	typedef struct wax_fontFeature_struct			// Binary equivalent of wax::FontFeature.
	{
		uint32_t	tag;							// Four letters, the first in the most significant byte.
		int			value;
	} wax_fontFeature;

	//____ wax_shapeSpec ________________________________________________________

	typedef struct wax_shapeSpec_struct				// NOT BINARY EQUIVALENT!!!
	{
		int			begin;
		int			bRightToLeft;
		int			end;
		const char*	language;						// BCP 47 tag or null.
		int			nbFeatures;
		const wax_fontFeature * pFeatures;
		uint32_t	script;							// ISO 15924 tag or 0.
		wax_spx		size;
		const char*	text;							// UTF-8, not null terminated.
		int			textLength;						// Length of text in bytes.
	} wax_shapeSpec;

	//____ wax_shapedGlyph ______________________________________________________

	typedef struct wax_shapedGlyph_struct			// Binary equivalent of wax::ShapedGlyph.
	{
		wax_glyphId	id;
		int			cluster;
		wax_spx		advance;
		wax_spx		offsetX;
		wax_spx		offsetY;
	} wax_shapedGlyph;

	//____ wax_shapeCursor ______________________________________________________

	typedef struct wax_shapeCursor_struct			// Binary equivalent of wax::ShapeCursor. Zero it, or call wax_initShapeCursor(), to start.
	{
		int			segmentBegin;
		int			segmentEnd;
		void *		pFont;
		void *		pPrevFont;
		int			glyphsDone;
		int			segmentGlyphs;
	} wax_shapeCursor;

	//____ wax_glyphChunk _______________________________________________________

	typedef struct wax_glyphChunk_struct			// NOT BINARY EQUIVALENT!!!
	{
		wax_obj		font;							// Not retained.
		int			begin;
		int			end;
		int			nbGlyphs;
	} wax_glyphChunk;


	//____ Metrics ______________________________________________________________

	WAX_EXPORT void			wax_getFontMetrics(wax_obj font, wax_spx size, wax_fontMetrics * pMetrics);

	//____ Glyphs _______________________________________________________________

	WAX_EXPORT wax_glyphId	wax_getGlyphId(wax_obj font, uint32_t chr);
	WAX_EXPORT wax_spx		wax_getGlyphAdvance(wax_obj font, wax_glyphId glyph, wax_spx size);
	WAX_EXPORT wax_spx		wax_getKerning(wax_obj font, wax_glyphId left, wax_glyphId right, wax_spx size);
	WAX_EXPORT int			wax_getGlyphBitmap(wax_obj font, wax_glyphId glyph, wax_spx size, wax_glyphBitmap * pBitmap);

	WAX_EXPORT wax_obj		wax_createSurfaceFromGlyph(wax_obj font, wax_glyphId glyph, wax_spx size, const wax_surfaceBP* blueprint, wax_obj surfaceFactory);

	//____ Shaping ______________________________________________________________

	// Shapes with the font itself, without backup fonts, and writes glyphs from firstGlyph on,
	// as many whole clusters as fit in maxGlyphs. Returns the number written and sets
	// *pTotalGlyphs to the number of all. See Font::shape().

	WAX_EXPORT int			wax_shapeText(wax_obj font, const wax_shapeSpec * pSpec, int firstGlyph, wax_shapedGlyph * pGlyphs, int maxGlyphs, int * pTotalGlyphs);

	// Shapes with the font and its backup fonts, the next glyphs of one font at a time.
	// Returns 0 when all are written. See Font::shapeWithFallback().

	WAX_EXPORT void			wax_initShapeCursor(wax_shapeCursor * pCursor);
	WAX_EXPORT int			wax_shapeWithFallback(wax_obj font, const wax_shapeSpec * pSpec, wax_shapeCursor * pCursor, wax_shapedGlyph * pGlyphs, int maxGlyphs, wax_glyphChunk * pChunk);

	//____ Misc _________________________________________________________________

	WAX_EXPORT int			wax_nbGlyphs(wax_obj font);
	WAX_EXPORT int			wax_isMonospace(wax_obj font);
	WAX_EXPORT int			wax_isMonochrome(wax_obj font);

	WAX_EXPORT wax_obj		wax_getBackupFont(wax_obj font);


#ifdef __cplusplus
}
#endif

#endif
