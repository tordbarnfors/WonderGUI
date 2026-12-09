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
#include <wg_numberlayout.h>
#include <wax_device.h>
#include <wg_util.h>
#include <wax_utf8.h>

#include <algorithm>

namespace wg
{

	const TypeInfo NumberLayout::TYPEINFO = { "NumberLayout", &Object::TYPEINFO };

	using namespace Util;


	//____ typeInfo() _________________________________________________________

	const TypeInfo& NumberLayout::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _renderSegments() ____________________________________________________

	void NumberLayout::_renderSegments(GfxDevice* pDevice, const Segment * pSegments, int nbSegments, const TextStyle * pBaseStyle, CoordSPX pos, int scale, State state) const
	{
		TextAttr		baseAttr;
		pBaseStyle->exportAttr(state, &baseAttr, scale);

		Color	baseTint = pDevice->tintColor();

		for( int seg = 0 ; seg < nbSegments ; seg++ )
		{
			const Segment& segment = pSegments[seg];

			TextAttr attr = baseAttr;
			if( segment.pStyle )
				segment.pStyle->addToAttr(state, &attr, scale);

			Color textTint = baseTint * attr.color;
			Color colorGlyphTint = Color::White;
			colorGlyphTint.a = attr.color.a;
			colorGlyphTint = baseTint * colorGlyphTint;

			pDevice->setTintColor(textTint);
			bool bColorTint = false;

			FontFeature	features[TextAttr::c_maxFeatures + 1];
			ShapeSpec	spec;
			_shapeSpec( segment.text, attr, features, spec );

			ShapedGlyph	glyphs[32];
			ShapeCursor	cursor;
			GlyphChunk	chunk;

			while( attr.pFont->shapeWithFallback( spec, cursor, glyphs, 32, chunk ) )
			{
				for( int i = 0 ; i < chunk.nbGlyphs ; i++ )
				{
					const ShapedGlyph& glyph = glyphs[i];

					GlyphBitmap bitmap;
					if( !Unicode::isSpace( Utf8::codepointAt(segment.text, glyph.cluster) ) && chunk.pFont->glyphBitmap(glyph.id, attr.size, bitmap) )
					{
						if( bitmap.bColor != bColorTint )				// Glyphs with colors of their own only take the alpha of the text.
						{
							bColorTint = bitmap.bColor;
							pDevice->setTintColor( bColorTint ? colorGlyphTint : textTint );
						}

						pDevice->setBlitSource(bitmap.pSurface);
						pDevice->blit(CoordSPX(pos.x + glyph.offsetX + bitmap.bearingX, pos.y + glyph.offsetY + bitmap.bearingY), bitmap.rect);
					}
					pos.x += glyph.advance;
				}
			}
		}

		pDevice->setTintColor(baseTint);
	}

	//____ _segmentsSizeBaseline() ____________________________________________

	std::tuple<SizeSPX, spx> NumberLayout::_segmentsSizeBaseline(const Segment * pSegments, int nbSegments, const TextStyle * pBaseStyle, int scale, State state) const
	{
		TextAttr		baseAttr;
		pBaseStyle->exportAttr(state, &baseAttr, scale);

		spx maxAscend = 0;
		spx maxDescend = 0;
		spx width = 0;

		for( int seg = 0 ; seg < nbSegments ; seg++ )
		{
			const Segment& segment = pSegments[seg];

			TextAttr attr = baseAttr;
			if( segment.pStyle )
				segment.pStyle->addToAttr(state, &attr, scale);

			FontMetrics metrics = attr.pFont->metrics(attr.size);
			maxAscend = std::max(maxAscend, metrics.ascend);
			maxDescend = std::max(maxDescend, metrics.descend);

			FontFeature	features[TextAttr::c_maxFeatures + 1];
			ShapeSpec	spec;
			_shapeSpec( segment.text, attr, features, spec );

			ShapedGlyph	glyphs[32];
			ShapeCursor	cursor;
			GlyphChunk	chunk;

			while( attr.pFont->shapeWithFallback( spec, cursor, glyphs, 32, chunk ) )
			{
				for( int i = 0 ; i < chunk.nbGlyphs ; i++ )
					width += glyphs[i].advance;
			}
		}

		SizeSPX size( width, maxAscend + maxDescend );
		return  std::make_tuple(Util::alignUp(size),maxAscend);
	}

	//____ _shapeSpec() _______________________________________________________

	// Numbers are shaped with tabular figures, of the same width, so that a changing value
	// doesn't move around, unless the style says otherwise. pFeatures has room for
	// TextAttr::c_maxFeatures + 1.

	void NumberLayout::_shapeSpec( std::string_view text, const TextAttr& attr, FontFeature * pFeatures, ShapeSpec& spec ) const
	{
		int nbFeatures = 0;
		bool bHasTnum = false;
		for( int i = 0 ; i < attr.nbFeatures ; i++ )
		{
			pFeatures[nbFeatures++] = attr.features[i];
			if( attr.features[i].tag == fontTag("tnum") )
				bHasTnum = true;
		}
		if( !bHasTnum )
			pFeatures[nbFeatures++] = { fontTag("tnum"), 1 };

		spec.text = text;
		spec.begin = 0;
		spec.end = int(text.size());
		spec.size = attr.size;
		spec.nbFeatures = nbFeatures;
		spec.pFeatures = pFeatures;
		spec.language = attr.language.empty() ? nullptr : attr.language.c_str();
	}

} // namespace wg
