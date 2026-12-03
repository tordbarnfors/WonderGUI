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
#include <wg_plugincalls.h>
#include <wg_pluginfont.h>
#include <wg_pluginsurface.h>

namespace wg
{

	const TypeInfo	PluginFont::TYPEINFO = { "PluginFont", &Font::TYPEINFO };


	//____ constructor ____________________________________________________________

	PluginFont::PluginFont( wax_obj cFont, Font * pBackupFont ) : Font(pBackupFont), m_cFont(cFont)
	{
		PluginCalls::object->retain(cFont);
	}

	//____ Destructor _____________________________________________________________

	PluginFont::~PluginFont()
	{
		PluginCalls::object->release(m_cFont);
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ metrics() __________________________________________________________

	FontMetrics PluginFont::metrics( spx size )
	{
		wax_fontMetrics m;
		PluginCalls::font->getFontMetrics(m_cFont, size, &m);

		FontMetrics metrics;
		metrics.ascend					= m.ascend;
		metrics.descend					= m.descend;
		metrics.lineGap					= m.lineGap;
		metrics.maxAdvance				= m.maxAdvance;
		metrics.strikethroughPos		= m.strikethroughPos;
		metrics.strikethroughThickness	= m.strikethroughThickness;
		metrics.underlinePos			= m.underlinePos;
		metrics.underlineThickness		= m.underlineThickness;
		metrics.whitespaceAdvance		= m.whitespaceAdvance;
		return metrics;
	}

	//____ glyphId() __________________________________________________________

	GlyphId PluginFont::glyphId( char32_t character )
	{
		return PluginCalls::font->getGlyphId(m_cFont, character);
	}

	//____ advance() __________________________________________________________

	spx PluginFont::advance( GlyphId glyph, spx size )
	{
		return PluginCalls::font->getGlyphAdvance(m_cFont, glyph, size);
	}

	//____ kerning() ___________________________________________________________

	spx PluginFont::kerning( GlyphId left, GlyphId right, spx size )
	{
		return PluginCalls::font->getKerning(m_cFont, left, right, size);
	}

	//____ shape() ____________________________________________________________

	void PluginFont::shape( const ShapeSpec& spec, std::vector<ShapedGlyph>& glyphs )
	{
		if( spec.end <= spec.begin )
			return;

		wax_shapeSpec cSpec;
		cSpec.begin			= spec.begin;
		cSpec.bRightToLeft	= spec.bRightToLeft;
		cSpec.end			= spec.end;
		cSpec.language		= spec.language;
		cSpec.nbFeatures	= spec.nbFeatures;
		cSpec.pFeatures		= reinterpret_cast<const wax_fontFeature*>(spec.pFeatures);
		cSpec.script		= spec.script;
		cSpec.size			= spec.size;
		cSpec.text			= spec.text.data();
		cSpec.textLength	= int(spec.text.size());

		// A glyph per byte is enough unless shaping adds glyphs, then we ask again.

		size_t	first = glyphs.size();
		int		maxGlyphs = spec.end - spec.begin;

		glyphs.resize( first + maxGlyphs );
		int nbGlyphs = PluginCalls::font->shapeText(m_cFont, &cSpec, (wax_shapedGlyph*) (glyphs.data() + first), maxGlyphs);

		if( nbGlyphs > maxGlyphs )
		{
			glyphs.resize( first + nbGlyphs );
			nbGlyphs = PluginCalls::font->shapeText(m_cFont, &cSpec, (wax_shapedGlyph*) (glyphs.data() + first), nbGlyphs);
		}

		glyphs.resize( first + nbGlyphs );
	}

	//____ nbGlyphs() __________________________________________________________

	int PluginFont::nbGlyphs()
	{
		return PluginCalls::font->nbGlyphs(m_cFont);
	}

	//____ isMonospace() __________________________________________________________

	bool PluginFont::isMonospace()
	{
		return PluginCalls::font->isMonospace(m_cFont);
	}

	//____ isMonochrome() _________________________________________________________

	bool PluginFont::isMonochrome()
	{
		return PluginCalls::font->isMonochrome(m_cFont);
	}

} // namespace wg
