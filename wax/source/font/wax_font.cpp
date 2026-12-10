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
#include <wax_font.h>
#include <wax_base.h>
#include <wax_utf8.h>
#include <wax_unicode.h>

#include <algorithm>

namespace wax
{

	const TypeInfo Font::TYPEINFO = { "Font", &Object::TYPEINFO };

	//____ constructor ________________________________________________________

	// Up to c_maxBackupFonts. Null entries are left out.

	Font::Font( const std::vector<Font_p>& backupFonts )
	{
		for( auto& pFont : backupFonts )
		{
			if( !pFont )
				continue;

			if( m_nbBackupFonts == c_maxBackupFonts )
			{
				Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "More backup fonts than a font can have, the last are left out", this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}
			m_backupFonts[m_nbBackupFonts++] = pFont;
		}
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& Font::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ isMonochrome() ______________________________________________________

	bool Font::isMonochrome()
	{
		return true;
	}

	//____ glyphAsSurface() ___________________________________________________

	Surface_p Font::glyphAsSurface( GlyphId glyph, spx size, const Surface::Blueprint& _bp, SurfaceFactory * pFactory )
	{
		GlyphBitmap bitmap;
		if( !glyphBitmap(glyph, size, bitmap) )
			return nullptr;

		if( pFactory == nullptr )
			pFactory = Base::defaultSurfaceFactory();

		if( !pFactory )
			return nullptr;

		RectI pixelRect = bitmap.rect/64;

		Surface::Blueprint bp = _bp;
		if( bp.size.isEmpty() )
			bp.size = pixelRect.size();

		auto pSurface = pFactory->createSurface(bp);
		pSurface->copy({ 0,0 }, bitmap.pSurface, pixelRect );
		return pSurface;
	}

	//____ lineMetrics() ______________________________________________________

	// The metrics of this font with the largest ascend and descend of all its fonts, so that
	// lines have room for the glyphs of the backup fonts.

	FontMetrics Font::lineMetrics( spx size )
	{
		FontMetrics m = metrics(size);
		for( int i = 0 ; i < m_nbBackupFonts ; i++ )
		{
			FontMetrics backup = m_backupFonts[i]->metrics(size);
			m.ascend = std::max( m.ascend, backup.ascend );
			m.descend = std::max( m.descend, backup.descend );
		}
		return m;
	}

	//____ nominalGlyph() _____________________________________________________

	GlyphId Font::nominalGlyph( char32_t character )
	{
		GlyphId id = _nominalGlyph(character);
		if( id != 0 )
			return id;

		for( int i = 0 ; i < m_nbBackupFonts ; i++ )
		{
			id = m_backupFonts[i]->_nominalGlyph(character);
			if( id != 0 )
				return id | (GlyphId(i + 1) << 24);
		}
		return 0;
	}

	//____ glyphFont() ________________________________________________________

	Font * Font::glyphFont( GlyphId glyph )
	{
		return _font( _fontIndex(glyph) );
	}

	//____ advance() __________________________________________________________

	spx Font::advance( GlyphId glyph, spx size )
	{
		Font * pFont = glyphFont(glyph);
		return pFont ? pFont->_advance( _ownGlyph(glyph), size ) : 0;
	}

	//____ kerning() __________________________________________________________

	spx Font::kerning( GlyphId left, GlyphId right, spx size )
	{
		if( _fontIndex(left) != _fontIndex(right) )
			return 0;

		Font * pFont = glyphFont(left);
		return pFont ? pFont->_kerning( _ownGlyph(left), _ownGlyph(right), size ) : 0;
	}

	//____ glyphBitmap() ______________________________________________________

	bool Font::glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
	{
		Font * pFont = glyphFont(glyph);
		return pFont ? pFont->_glyphBitmap( _ownGlyph(glyph), size, bitmap ) : false;
	}

	//____ _backupIndex() _____________________________________________________

	// Where a font is among this font and its backup fonts: 0 for this, 1 for the first backup font.

	int Font::_backupIndex( Font * pFont )
	{
		if( pFont == this )
			return 0;
		for( int i = 0 ; i < m_nbBackupFonts ; i++ )
			if( m_backupFonts[i] == pFont )
				return i + 1;
		return 0;
	}

	//____ _shapeGlyphs() ______________________________________________________

	// For fonts that don't shape: one glyph per character, with the kerning against the
	// next character added to its advance. Spaces get the whitespace advance and no glyph,
	// as do other space characters the font has no glyph for. Each glyph is its own
	// cluster, so any number of them fits, and nothing is kept between calls.

	int Font::_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, bool bSplitCluster, int& totalGlyphs )
	{
		int total = 0;
		for( int ofs = spec.begin ; ofs < spec.end ; total++ )
			Utf8::decode( spec.text, ofs );

		totalGlyphs = total;

		int nbGlyphs = std::min( total - firstGlyph, maxGlyphs );
		if( nbGlyphs <= 0 )
			return 0;

		// Glyph k of a right-to-left text is character total-1-k, so the glyphs asked for are
		// characters in the opposite order.

		int firstChar = spec.bRightToLeft ? total - firstGlyph - nbGlyphs : firstGlyph;

		int ofs = spec.begin;
		for( int i = 0 ; i < firstChar ; i++ )
			Utf8::decode( spec.text, ofs );

		spx whitespaceAdvance = -1;

		auto glyphOf = [&]( char32_t c, bool& bSpace )
		{
			bSpace = Unicode::isSpace(c) && (c == ' ' || c == 0xA0 || _nominalGlyph(c) == 0);
			return bSpace ? GlyphId(0) : _nominalGlyph(c);
		};

		bool	bSpace;
		int		charBegin = ofs;
		GlyphId	id = glyphOf( Utf8::decode(spec.text, ofs), bSpace );

		for( int i = 0 ; i < nbGlyphs ; i++ )
		{
			ShapedGlyph glyph;
			glyph.cluster = charBegin;
			glyph.id = id;

			if( bSpace )
			{
				if( whitespaceAdvance < 0 )
					whitespaceAdvance = metrics(spec.size).whitespaceAdvance;
				glyph.advance = whitespaceAdvance;
			}
			else if( id != 0 )
				glyph.advance = _advance(id, spec.size);

			// The next character, for kerning and the next glyph.

			bool	bNextSpace = true;
			GlyphId	nextId = 0;
			int		nextBegin = ofs;
			if( ofs < spec.end )
				nextId = glyphOf( Utf8::decode(spec.text, ofs), bNextSpace );

			if( id != 0 && nextId != 0 && !bSpace && !bNextSpace )
				glyph.advance += _kerning(id, nextId, spec.size);

			pGlyphs[spec.bRightToLeft ? nbGlyphs - 1 - i : i] = glyph;

			id = nextId;
			bSpace = bNextSpace;
			charBegin = nextBegin;
		}
		return nbGlyphs;
	}

	//____ _clusterFont() _____________________________________________________

	/*
		The font for a grapheme cluster: the first of this font and its backup fonts that
		has glyphs for all its characters, apart from the default ignorable ones. A
		cluster of only those stays with the font before it. Every font has spaces, from
		glyphs or from its whitespace advance, so spaces are taken from the first font, as
		fonts for emoji or symbols can have spaces of another width, and are never missing.
		A variation selector asks for the emoji (U+FE0F) or the text (U+FE0E) presentation,
		so fonts with colors, or without, are tried first. Null if no font has the cluster.
	*/

	Font * Font::_clusterFont( std::string_view text, int begin, int end, Font * pPrevFont )
	{
		int		presentation = 0;			// 1 for emoji, -1 for text.
		bool	bOnlyIgnorable = true;

		for( int ofs = begin ; ofs < end ; )
		{
			char32_t c = Utf8::decode(text, ofs);
			if( c == 0xFE0F )
				presentation = 1;
			else if( c == 0xFE0E )
				presentation = -1;
			else if( !Unicode::isDefaultIgnorable(c) )
				bOnlyIgnorable = false;
		}

		if( bOnlyIgnorable )
			return pPrevFont;

		auto hasAll = [&]( Font * pFont )
		{
			for( int ofs = begin ; ofs < end ; )
			{
				char32_t c = Utf8::decode(text, ofs);
				if( !Unicode::isDefaultIgnorable(c) && !Unicode::isSpace(c) && pFont->_nominalGlyph(c) == 0 )
					return false;
			}
			return true;
		};

		int nbFonts = 1 + m_nbBackupFonts;

		if( presentation != 0 )
		{
			for( int i = 0 ; i < nbFonts ; i++ )
			{
				Font * pFont = _font(i);
				if( pFont->isMonochrome() == (presentation < 0) && hasAll(pFont) )
					return pFont;
			}
		}

		for( int i = 0 ; i < nbFonts ; i++ )
		{
			Font * pFont = _font(i);
			if( hasAll(pFont) )
				return pFont;
		}

		return nullptr;
	}

	//____ GraphemeWalker _____________________________________________________

	// Steps through the grapheme clusters of a text a window at a time, so that no
	// buffer as long as the text is needed. A window starts at a boundary and only
	// its boundaries before the last one are trusted, unless it reaches the end.

	namespace
	{
		class GraphemeWalker
		{
		public:
			GraphemeWalker( std::string_view text, int end ) : m_text(text), m_end(end) {}

			// End of the grapheme cluster that begins at ofs.

			int clusterEnd( int ofs )
			{
				if( ofs < m_winBegin || ofs >= m_trusted )
					_load(ofs);

				int i = ofs + 1;
				while( i < m_trusted && m_boundaries[i - m_winBegin] == 0 )
					i++;
				return i;
			}

		private:
			void _load( int ofs )
			{
				int len = std::min( m_end - ofs, int(sizeof(m_boundaries)) );
				Unicode::graphemeBoundaries( m_text.substr(ofs, len), m_boundaries );

				m_winBegin = ofs;
				m_trusted = ofs + len;
				if( m_trusted < m_end )
				{
					int last = len - 1;
					while( last > 0 && m_boundaries[last] == 0 )
						last--;
					if( last > 0 )
						m_trusted = ofs + last;			// Else one cluster longer than the window, cut.
				}
			}

			std::string_view	m_text;
			int					m_end;
			int					m_winBegin = 0;
			int					m_trusted = 0;
			uint8_t				m_boundaries[256];
		};
	}

	//____ _segmentEnd() ______________________________________________________

	// The end of the characters from begin on that have the same font, up to limit, and
	// the font, given the font of the last character before begin that has one.

	int Font::_segmentEnd( const ShapeSpec& spec, int begin, int limit, Font * pPrevFont, Font *& pFont )
	{
		GraphemeWalker walker( spec.text, limit );

		int end = walker.clusterEnd(begin);
		pFont = _clusterFont( spec.text, begin, end, pPrevFont );
		if( pFont )
			pPrevFont = pFont;

		while( end < limit )
		{
			int next = walker.clusterEnd(end);
			Font * pNextFont = _clusterFont( spec.text, end, next, pPrevFont );
			if( pNextFont != pFont )
				break;
			end = next;
		}
		return end;
	}

	//____ shape() ____________________________________________________________

	/*
		Shapes with this font and its backup fonts. The font is chosen for each grapheme
		cluster (_clusterFont()), and clusters next to each other with the same font are
		shaped together, as a segment. Clusters that no font has are shown as the missing
		glyph of the first font that has one, a glyph per cluster. The glyphs of a backup
		font get its place in the chain in their GlyphId.

		The glyphs come in display order, so for right-to-left text the segments of the
		last characters come first. The cursor holds the segment being written. The next
		segment is found from it, after it in the text for left-to-right text, and before it
		for right-to-left text, by going through the text from its beginning, as the font of
		a cluster depends on those before it. Glyphs of as many segments as fit are written,
		in whole clusters, unless not even one cluster fits in the whole buffer.
	*/

	int Font::shape( const ShapeSpec& spec, ShapeCursor& cursor, ShapedGlyph * pGlyphs, int maxGlyphs )
	{
		if( spec.end <= spec.begin || maxGlyphs <= 0 )
			return 0;

		int written = 0;

		while( written < maxGlyphs )
		{
			// To the next segment if this one is done.

			if( cursor.segmentBegin < 0 || cursor.glyphsDone >= cursor.segmentGlyphs )
			{
				if( !spec.bRightToLeft )
				{
					int begin = cursor.segmentBegin < 0 ? spec.begin : cursor.segmentEnd;
					if( begin >= spec.end )
						break;

					Font * pPrevFont = cursor.segmentBegin < 0 ? this : (cursor.pFont ? cursor.pFont : cursor.pPrevFont);

					cursor.segmentBegin = begin;
					cursor.pPrevFont = pPrevFont;
					cursor.segmentEnd = _segmentEnd( spec, begin, spec.end, pPrevFont, cursor.pFont );
				}
				else
				{
					int limit = cursor.segmentBegin < 0 ? spec.end : cursor.segmentBegin;
					if( limit <= spec.begin )
						break;

					// The last segment before limit.

					Font *	pPrevFont = this;
					int		begin = spec.begin;
					while( true )
					{
						Font * pFont;
						int end = _segmentEnd( spec, begin, limit, pPrevFont, pFont );

						if( end >= limit )
						{
							cursor.segmentBegin = begin;
							cursor.segmentEnd = end;
							cursor.pFont = pFont;
							cursor.pPrevFont = pPrevFont;
							break;
						}

						if( pFont )
							pPrevFont = pFont;
						begin = end;
					}
				}

				cursor.glyphsDone = 0;
				cursor.segmentGlyphs = -1;
			}

			// Glyphs of the segment.

			ShapeSpec sub = spec;
			sub.begin = cursor.segmentBegin;
			sub.end = cursor.segmentEnd;

			ShapedGlyph *	pOut = pGlyphs + written;
			int				room = maxGlyphs - written;
			int				nbGlyphs;
			GlyphId			fontBits;

			if( cursor.pFont )
			{
				nbGlyphs = cursor.pFont->_shapeGlyphs( sub, cursor.glyphsDone, pOut, room, written == 0, cursor.segmentGlyphs );
				fontBits = GlyphId(_backupIndex(cursor.pFont)) << 24;
			}
			else
			{
				// A missing glyph for each cluster, from the first font that has one.

				GlyphId id = nominalGlyph( c_missingGlyphChar );
				if( id == 0 )
					id = nominalGlyph( '?' );
				spx glyphAdvance = advance(id, spec.size);

				GraphemeWalker walker( spec.text, sub.end );

				int total = 0;
				for( int ofs = sub.begin ; ofs < sub.end ; total++ )
					ofs = walker.clusterEnd(ofs);
				cursor.segmentGlyphs = total;

				nbGlyphs = std::min( total - cursor.glyphsDone, room );
				int firstCluster = spec.bRightToLeft ? total - cursor.glyphsDone - nbGlyphs : cursor.glyphsDone;

				int ofs = sub.begin;
				for( int i = 0 ; i < firstCluster ; i++ )
					ofs = walker.clusterEnd(ofs);

				for( int i = 0 ; i < nbGlyphs ; i++ )
				{
					ShapedGlyph& glyph = pOut[spec.bRightToLeft ? nbGlyphs - 1 - i : i];
					glyph = ShapedGlyph();
					glyph.id = _ownGlyph(id);
					glyph.cluster = ofs;
					glyph.advance = glyphAdvance;
					ofs = walker.clusterEnd(ofs);
				}
				fontBits = GlyphId(_fontIndex(id)) << 24;
			}

			// Glyphs of a backup font get its place. Glyph 0 stays 0, which draws nothing in any font.

			if( fontBits != 0 )
				for( int i = 0 ; i < nbGlyphs ; i++ )
					if( pOut[i].id != 0 )
						pOut[i].id |= fontBits;

			cursor.glyphsDone += nbGlyphs;
			written += nbGlyphs;

			// A cluster that doesn't fit in what is left of the buffer waits for the next call.

			if( cursor.glyphsDone < cursor.segmentGlyphs && nbGlyphs < room )
				break;
			if( nbGlyphs == 0 && cursor.segmentGlyphs > 0 )
				break;
		}

		return written;
	}

} // namespace wax
