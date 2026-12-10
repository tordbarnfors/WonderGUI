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
/*
	TODO: Support kerning.
	TODO: Support multiple font-files and surfaces.
	TODO: Support fallback-font.
	TODO: Set advance on whitespace glyph from whitespace-advance.
	TODO: Support charGap, just like lineGap, add onto all glyphs advance.
	TODO: Support multiple sizes?
	TODO: Support stretch-blitting?
*/

#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <wax_bitmapfont.h>
#include <wax_gridwalker.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>


inline int readUTF8Char( const char *& _pStr )
{
	// Bytes are read as uint8_t, but the pointer is only ever accessed as the const char * it is,
	// since accessing it through a uint8_t pointer reference breaks strict aliasing.

	int g = uint8_t(* _pStr++);
	if( g < 128 )
		return g;											// 1 byte character (7 bits data).

	if( (g & 0xE0) == 0xC0 )					// 2 bytes character (11 bits data).
	{
		uint8_t c1 = uint8_t(_pStr[0]);
		if( (c1 & 0xC0) != 0x80 )
			return 0xFFFD;
		
		_pStr += 1;
		return ((g & 0x1F) << 6) | int(c1 & 0x3F);
	}
	else if( (g & 0xF0) == 0xE0 )			// 3 bytes character (16 bits data).
	{
		uint8_t c1 = uint8_t(_pStr[0]);
		if( (c1 & 0xC0) != 0x80 )
			return 0xFFFD;

		uint8_t c2 = uint8_t(_pStr[1]);
		if( (c2 & 0xC0) != 0x80 )
			return 0xFFFD;

		_pStr += 2;
		return ((g & 0x0F) << 12) | (int(c1 & 0x3F) << 6) | int(c2 & 0x3F) ;
	}
	else if( (g & 0xF8) == 0xF0 )			// 4 bytes character (21 bits data).
	{
		uint8_t c1 = uint8_t(_pStr[0]);
		if( (c1 & 0xC0) != 0x80 )
			return 0xFFFD;

		uint8_t c2 = uint8_t(_pStr[1]);
		if( (c2 & 0xC0) != 0x80 )
			return 0xFFFD;

		uint8_t c3 = uint8_t(_pStr[2]);
		if( (c3 & 0xC0) != 0x80 )
			return 0xFFFD;

		_pStr += 3;
		return ((g & 0x07) << 18) | (int(c1 & 0x3F) << 12) | (int(c2 & 0x3F) << 6) | int(c3 & 0x3F);
	}
	else
		return 0xFFFD;					// Broken character (or more than 4 bytes which we don't support)

	return g;
}


namespace wax
{
	const TypeInfo	BitmapFont::TYPEINFO = { "BitmapFont", &Font::TYPEINFO };

	//____ constructor ____________________________________________________________

	BitmapFont::BitmapFont(Surface* pSurf, const char* pGlyphSpec, const std::vector<Font_p>& backupFonts ) : Font(backupFonts)
	{
		m_pSurface		= pSurf;

		m_nKerningGlyphs= 0;
		m_pKerningTable = 0;

		m_nGlyphs		= 0;
		m_bMonospace	= true;
		m_bMonochrome	= true;
		m_maxAdvance	= 0;
		m_spaceAdvance	= 0;
		m_lineGap		= 0;
		m_maxAscend		= 0;
		m_maxDescend	= 0;
		m_size			= 0;

		for( int i = 0 ; i < 256 ; i++ )
			m_glyphTab[i] = nullptr;

		_insertGlyphs(pSurf, pGlyphSpec);
	}


	//____ Destructor _____________________________________________________________

	BitmapFont::~BitmapFont()
	{
		for( int i = 0 ; i < 256 ; i++ )
		{
			if( m_glyphTab[i] )
				delete [] m_glyphTab[i];
		}

		if( m_pKerningTable )
			delete [] m_pKerningTable;
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& BitmapFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ metrics() __________________________________________________________

	// The glyphs are only drawn at one size, so the size is ignored. Decorations are
	// placed as FlowTextLayout placed them before fonts had them.

	FontMetrics BitmapFont::metrics( spx size )
	{
		spx designSize = m_size > 0 ? m_size : m_maxAscend + m_maxDescend;

		FontMetrics m;
		m.ascend					= m_maxAscend;
		m.descend					= m_maxDescend;
		m.lineGap					= m_lineGap;
		m.maxAdvance				= m_maxAdvance;
		m.whitespaceAdvance			= m_spaceAdvance;
		m.underlineThickness		= std::max( spx(64), Util::align(designSize / 16) );
		m.underlinePos				= std::max( spx(64), Util::align(designSize / 10) );
		m.strikethroughThickness	= m.underlineThickness;
		m.strikethroughPos			= -Util::align(designSize * 3 / 10 + m.strikethroughThickness / 2);
		return m;
	}

	//____ _nominalGlyph() _______________________________________________

	// Glyphs are identified by their character.

	GlyphId BitmapFont::_nominalGlyph( char32_t character )
	{
		const MyGlyph * pGlyph = _findGlyph(character);
		return (pGlyph && pGlyph->pSurface) ? GlyphId(character) : 0;
	}

	//____ _advance() ____________________________________________________

	spx BitmapFont::_advance( GlyphId glyph, spx size )
	{
		const MyGlyph * pGlyph = glyph != 0 ? _findGlyph(glyph) : nullptr;
		return pGlyph ? pGlyph->advance : 0;
	}

	//____ _glyphBitmap() ________________________________________________

	bool BitmapFont::_glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
	{
		const MyGlyph * pGlyph = glyph != 0 ? _findGlyph(glyph) : nullptr;

		if( pGlyph && pGlyph->pSurface )
		{
			bitmap.bColor	= false;
			bitmap.pSurface	= pGlyph->pSurface;
			bitmap.rect		= pGlyph->rect;
			bitmap.bearingX	= pGlyph->bearingX;
			bitmap.bearingY	= pGlyph->bearingY;
			return true;
		}

		bitmap.pSurface = nullptr;
		return false;
	}

	//____ _findGlyph() _______________________________________________________

	const BitmapFont::MyGlyph * BitmapFont::_findGlyph( char32_t chr ) const
	{
		if( chr <= 0xFFFF )
		{
			MyGlyph * pPage = m_glyphTab[chr >> 8];
			return pPage ? &pPage[chr & 0xFF] : nullptr;
		}

		auto it = m_extendedGlyphs.find(chr);
		return it != m_extendedGlyphs.end() ? &it->second : nullptr;
	}

	//____ _glyphSlot() _______________________________________________________

	BitmapFont::MyGlyph * BitmapFont::_glyphSlot( char32_t chr )
	{
		if( chr <= 0xFFFF )
		{
			int tab = chr >> 8;
			if (m_glyphTab[tab] == nullptr)
				m_glyphTab[tab] = new MyGlyph[256];

			return &m_glyphTab[tab][chr & 0xFF];
		}

		return &m_extendedGlyphs[chr];
	}


	//____ _kerning() ____________________________________________________

	spx BitmapFont::_kerning( GlyphId left, GlyphId right, spx size )
	{
		if( !m_pKerningTable || left == 0 || right == 0 )
			return 0;

		const MyGlyph * pLeft = _findGlyph(left);
		const MyGlyph * pRight = _findGlyph(right);
		if( !pLeft || !pRight )
			return 0;

		return m_pKerningTable[ (pLeft->kerningIndex * m_nKerningGlyphs) + pRight->kerningIndex ]*64;
	}


	//____ _insertGlyphs() _________________________________________________________

	void BitmapFont::_insertGlyphs( Surface * pSurf, const char* pGlyphSpec )
	{
		// Get section pointers

		const char* pInfoBeg = strstr(pGlyphSpec, "[INFO BEGIN]");
		const char* pInfoEnd = strstr(pGlyphSpec, "[INFO END]");

		const char* pCharmapBeg = strstr(pGlyphSpec, "[CHARMAP BEGIN]");
		const char* pCharmapEnd = strstr(pGlyphSpec, "[CHARMAP END]");

		const char* pKerningBeg = strstr(pGlyphSpec, "[KERNING BEGIN]");
		const char* pKerningEnd = strstr(pGlyphSpec, "[KERNING END]");

		if (!pInfoBeg)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Missing [INFO BEGIN] section.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		if (!pInfoEnd)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Missing [INFO END] section.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		if (!pCharmapBeg)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Missing [CHARMAP BEGIN] section.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		if (!pCharmapEnd)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Missing [CHARMAP END] section.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		// Advance pointers

		pInfoBeg += 12;
		pCharmapBeg += 15;

		if (pKerningBeg)
			pKerningBeg += 15;

		// Read info

		int	size = 0, whitespace = 0, monochrome = -1, baseline = 0, linegap = 0;

		const char* pSize = strstr(pInfoBeg, "SIZE:");
		const char* pWhitespace = strstr(pInfoBeg, "WHITESPACE:");
		const char* pMonochrome = strstr(pInfoBeg, "MONOCHROME:");
		const char* pBaseline = strstr(pInfoBeg, "BASELINE:");
		const char* pLineGap = strstr(pInfoBeg, "LINEGAP:");

		if (pSize && pSize < pInfoEnd)
			size = (int) strtol(pSize + 5, nullptr, 10);

		if (pWhitespace && pWhitespace < pInfoEnd)
			whitespace = (int) strtol(pWhitespace + 11, nullptr, 10);

		if(pMonochrome && pMonochrome < pInfoEnd)
			monochrome = (int) strtol(pMonochrome + 11, nullptr, 10);

		if (pBaseline && pBaseline < pInfoEnd)
			baseline = (int) strtol(pBaseline + 9, nullptr, 10);

		if (pLineGap && pLineGap < pInfoEnd)
			linegap = (int) strtol(pLineGap + 8, nullptr, 10);


		// Read charmap and surface-grid

		int	maxAdvance = 0;
		int maxDescend = 0;
		int firstAdvance = -1;
		bool bMonospace = true;

		const char* pChar = pCharmapBeg;
		while ((*pChar == 10 || *pChar == 13) && pChar < pCharmapEnd)
			readUTF8Char(pChar);


		PixelBuffer pixelBuffer = pSurf->allocPixelBuffer();
		pSurf->pushPixels(pixelBuffer);

		GridWalker	gw(pixelBuffer);

		if (!gw.firstLine())
		{
			//TODO: Error handling!
		}

		while (pChar < pCharmapEnd)
		{
			char32_t ch = readUTF8Char(pChar);

			if (ch != 10 && ch != 13)
			{
				RectI r;
				r = gw.nextCell();
				if (r.isEmpty())
				{
					gw.nextLine();
					r = gw.firstCell();
				}

				if (!r.isEmpty())
				{
					auto * pGlyph = _glyphSlot(ch);

					if (!pGlyph->pSurface)
					{
						pGlyph->advance = r.w * 64;
						pGlyph->bearingX = 0;
						pGlyph->bearingY = -baseline*64;
						pGlyph->kerningIndex = 0;
						pGlyph->pSurface = pSurf;
						pGlyph->rect = r * 64;

						if (firstAdvance == -1)
							firstAdvance = r.w;

						if (r.w != firstAdvance)
							bMonospace = false;

						if (r.w > maxAdvance)
							maxAdvance = r.w;

						if (r.h - baseline > maxDescend)
							maxDescend = r.h - baseline;

						m_nGlyphs++;
					}
				}
			}
		}

		pSurf->freePixelBuffer(pixelBuffer);

		// Fill in font data.

		if (size > 0)
			m_size = size * 64;

		if (monochrome >= 0)
			m_bMonochrome = monochrome;

		if (linegap * 64 > m_lineGap)
			m_lineGap = linegap * 64;

		if (whitespace * 64 > m_spaceAdvance)
			m_spaceAdvance = whitespace * 64;

		if (bMonospace == false)
			m_bMonospace = false;

		if (maxAdvance * 64 > m_maxAdvance)
			m_maxAdvance = maxAdvance * 64;

		if (baseline * 64 > m_maxAscend)
			m_maxAscend = baseline * 64;

		if (maxDescend * 64 > m_maxDescend)
			m_maxDescend = maxDescend * 64;
	}

} // namespace wax
