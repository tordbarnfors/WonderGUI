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

	//____ fontFor() __________________________________________________________

	Font * Font::fontFor( char32_t character, GlyphId& glyph )
	{
		for( Font * pFont = this ; pFont != nullptr ; pFont = pFont->m_pBackupFont.rawPtr() )
		{
			GlyphId id = pFont->glyphId(character);
			if( id != 0 )
			{
				glyph = id;
				return pFont;
			}
		}

		glyph = 0;
		return nullptr;
	}

	//____ shape() ____________________________________________________________

	// For fonts that don't shape: one glyph per character, with kerning added to the
	// advance of the glyph to the left. Spaces get the whitespace advance and no glyph,
	// as do other space characters the font has no glyph for.

	void Font::shape( const ShapeSpec& spec, std::vector<ShapedGlyph>& glyphs )
	{
		size_t	first = glyphs.size();
		spx		whitespaceAdvance = -1;
		GlyphId	prev = 0;

		int ofs = spec.begin;
		while( ofs < spec.end )
		{
			ShapedGlyph glyph;
			glyph.cluster = ofs;

			char32_t c = Utf8::decode(spec.text, ofs);

			if( Unicode::isSpace(c) && (c == ' ' || c == 0xA0 || glyphId(c) == 0) )
			{
				if( whitespaceAdvance < 0 )
					whitespaceAdvance = metrics(spec.size).whitespaceAdvance;

				glyph.advance = whitespaceAdvance;
				prev = 0;
			}
			else
			{
				glyph.id = glyphId(c);
				if( glyph.id != 0 )
				{
					glyph.advance = advance(glyph.id, spec.size);
					if( prev != 0 )
						glyphs.back().advance += kerning(prev, glyph.id, spec.size);
				}
				prev = glyph.id;
			}

			glyphs.push_back(glyph);
		}

		if( spec.bRightToLeft )
			std::reverse( glyphs.begin() + first, glyphs.end() );
	}

	//____ shapeWithFallback() ________________________________________________

	/*
		Shapes with this font and its backup fonts. The font is chosen for each
		grapheme cluster: the first that has glyphs for all its characters, apart from
		the default ignorable ones, which stay with the font before them. Every font has
		spaces, from glyphs or from its whitespace advance, so spaces are taken from the
		first font, as fonts for emoji or symbols can have spaces of another width, and
		are never missing. Clusters that no font has are shown as the missing glyph of
		the first font that has one.

		Clusters next to each other with the same font are shaped together. The
		glyphs come in visual order, so for right-to-left text the runs of the last
		characters come first.
	*/

	void Font::shapeWithFallback( const ShapeSpec& spec, std::vector<ShapedGlyph>& glyphs, std::vector<GlyphRun>& runs )
	{
		int len = spec.end - spec.begin;
		if( len <= 0 )
			return;

		std::string_view text = spec.text.substr(spec.begin, len);

		uint8_t		shortBuffer[256];
		std::vector<uint8_t> longBuffer;

		uint8_t * pBoundaries = shortBuffer;
		if( len > int(sizeof(shortBuffer)) )
		{
			longBuffer.resize(len);
			pBoundaries = longBuffer.data();
		}

		Unicode::graphemeBoundaries( text, pBoundaries );

		// Split into segments of clusters with the same font.

		struct Segment
		{
			Font *	pFont;			// Null for clusters that no font has.
			int		begin;
			int		end;
		};

		std::vector<Segment> segments;

		auto addSegment = [&segments]( Font * pFont, int begin, int end )
		{
			if( !segments.empty() && segments.back().pFont == pFont )
				segments.back().end = end;
			else
				segments.push_back( { pFont, begin, end } );
		};

		Font *	pPrevFont = this;
		int		clusterBeg = 0;

		while( clusterBeg < len )
		{
			int clusterEnd = clusterBeg + 1;
			while( clusterEnd < len && pBoundaries[clusterEnd] == 0 )
				clusterEnd++;

			// Find the first font with glyphs for all characters of the cluster. A variation
			// selector asks for the emoji (U+FE0F) or the text (U+FE0E) presentation, so fonts with
			// colors, or without, are tried first.

			int		presentation = 0;			// 1 for emoji, -1 for text.
			bool	bOnlyIgnorable = true;

			for( int ofs = clusterBeg ; ofs < clusterEnd ; )
			{
				char32_t c = Utf8::decode(text, ofs);
				if( c == 0xFE0F )
					presentation = 1;
				else if( c == 0xFE0E )
					presentation = -1;
				else if( !Unicode::isDefaultIgnorable(c) )
					bOnlyIgnorable = false;
			}

			// Every font has spaces: those without glyphs for them give them the advance of a space.

			auto hasAll = [&]( Font * pFont )
			{
				for( int ofs = clusterBeg ; ofs < clusterEnd ; )
				{
					char32_t c = Utf8::decode(text, ofs);
					if( !Unicode::isDefaultIgnorable(c) && !Unicode::isSpace(c) && pFont->glyphId(c) == 0 )
						return false;
				}
				return true;
			};

			Font *	pClusterFont = nullptr;

			if( bOnlyIgnorable )
				pClusterFont = pPrevFont;
			else
			{
				if( presentation != 0 )
				{
					for( Font * pFont = this ; pFont != nullptr && !pClusterFont ; pFont = pFont->m_pBackupFont.rawPtr() )
					{
						if( pFont->isMonochrome() == (presentation < 0) && hasAll(pFont) )
							pClusterFont = pFont;
					}
				}

				for( Font * pFont = this ; pFont != nullptr && !pClusterFont ; pFont = pFont->m_pBackupFont.rawPtr() )
				{
					if( hasAll(pFont) )
						pClusterFont = pFont;
				}
			}

			addSegment( pClusterFont, spec.begin + clusterBeg, spec.begin + clusterEnd );

			if( pClusterFont )
				pPrevFont = pClusterFont;

			clusterBeg = clusterEnd;
		}

		// Shape the segments, in visual order.

		ShapeSpec sub = spec;

		int nbSegments = int(segments.size());
		for( int i = 0 ; i < nbSegments ; i++ )
		{
			const Segment& seg = segments[spec.bRightToLeft ? nbSegments - 1 - i : i];

			int first = int(glyphs.size());

			if( seg.pFont )
			{
				sub.begin = seg.begin;
				sub.end = seg.end;
				seg.pFont->shape( sub, glyphs );

				runs.push_back( { seg.pFont, first, int(glyphs.size()) } );
			}
			else
			{
				// One missing glyph for each cluster.

				GlyphId id;
				Font * pFont = fontFor( c_missingGlyphChar, id );
				if( !pFont )
					pFont = fontFor( '?', id );
				if( !pFont )
				{
					pFont = this;
					id = 0;
				}

				spx glyphAdvance = pFont->advance(id, spec.size);

				int ofs = seg.begin;
				while( ofs < seg.end )
				{
					ShapedGlyph glyph;
					glyph.id = id;
					glyph.cluster = ofs;
					glyph.advance = glyphAdvance;
					glyphs.push_back(glyph);

					ofs++;
					while( ofs < seg.end && pBoundaries[ofs - spec.begin] == 0 )
						ofs++;
				}

				if( spec.bRightToLeft )
					std::reverse( glyphs.begin() + first, glyphs.end() );

				runs.push_back( { pFont, first, int(glyphs.size()) } );
			}
		}
	}

} // namespace wax
