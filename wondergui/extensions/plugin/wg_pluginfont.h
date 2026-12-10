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
#ifndef WG_PLUGINFONT_DOT_H
#define WG_PLUGINFONT_DOT_H
#pragma once


#include <wg_c_types.h>
#include <wax_font.h>
#include <wg_types.h>


namespace wg
{
	class	PluginFont;
	typedef	StrongPtr<PluginFont>	PluginFont_p;
	typedef	WeakPtr<PluginFont>		PluginFont_wp;

	class PluginFont : public Font
	{
	public:


		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Metrics ______________________________________________________

		FontMetrics	metrics( spx size ) override;

		//.____ Glyphs ________________________________________________________

		GlyphId		glyphId( char32_t character ) override;
		spx			advance( GlyphId glyph, spx size ) override;
		spx			kerning( GlyphId left, GlyphId right, spx size ) override;

		//.____ Shaping _______________________________________________________


		//.____ Misc ___________________________________________________________

		int			nbGlyphs() override;
		bool		isMonospace() override;
		bool		isMonochrome() override;

		inline wax_obj	cObject() { return m_cFont; }

	protected:
		PluginFont( wax_obj cFont, Font * pBackupFont );

		int			_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, int& totalGlyphs ) override;
		~PluginFont();

		wax_obj		m_cFont;
	};



} // namespace wg

#endif //WG_PLUGINFONT_DOT_H
