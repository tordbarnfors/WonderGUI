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

	PluginFont::PluginFont( wax_obj cFont, const std::vector<Font_p>& backupFonts ) : Font(backupFonts), m_cFont(cFont)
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

	//____ _nominalGlyph() ____________________________________________________

	GlyphId PluginFont::_nominalGlyph( char32_t character )
	{
		return PluginCalls::font->getNominalGlyph(m_cFont, character);
	}

	//____ _advance() __________________________________________________________

	spx PluginFont::_advance( GlyphId glyph, spx size )
	{
		return PluginCalls::font->getGlyphAdvance(m_cFont, glyph, size);
	}

	//____ _kerning() __________________________________________________________

	spx PluginFont::_kerning( GlyphId left, GlyphId right, spx size )
	{
		return PluginCalls::font->getKerning(m_cFont, left, right, size);
	}

	//____ _shapeGlyphs() ____________________________________________________

	int PluginFont::_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, bool bSplitCluster, int& totalGlyphs )
	{
		totalGlyphs = 0;
		if( spec.end <= spec.begin )
			return 0;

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

		return PluginCalls::font->shapeGlyphs(m_cFont, &cSpec, firstGlyph, reinterpret_cast<wax_shapedGlyph*>(pGlyphs), maxGlyphs, bSplitCluster, &totalGlyphs);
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
