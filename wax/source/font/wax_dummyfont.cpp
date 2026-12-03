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
#include <wax_dummyfont.h>

namespace wax
{
	const TypeInfo DummyFont::TYPEINFO = { "DummyFont", &Font::TYPEINFO };

	//____ constructor ____________________________________________________________

	DummyFont::DummyFont() : Font(nullptr)
	{
	}

	//____ Destructor _____________________________________________________________

	DummyFont::~DummyFont()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& DummyFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ nbGlyphs() _________________________________________________________

	int DummyFont::nbGlyphs()
	{
		return 0;
	}

	//____ isMonospace() ______________________________________________________

	bool DummyFont::isMonospace()
	{
		return true;
	}

	//____ isMonochrome() _____________________________________________________

	bool DummyFont::isMonochrome()
	{
		return true;
	}

	//____ metrics() __________________________________________________________

	FontMetrics DummyFont::metrics( spx size )
	{
		FontMetrics m;
		m.ascend					= 64;
		m.lineGap					= 64;
		m.maxAdvance				= 64;
		m.whitespaceAdvance			= 64;
		m.underlinePos				= 64;
		m.underlineThickness		= 64;
		m.strikethroughPos			= -64;
		m.strikethroughThickness	= 64;
		return m;
	}

	//____ glyphId() __________________________________________________________

	GlyphId DummyFont::glyphId( char32_t character )
	{
		return 0;
	}

	//____ advance() __________________________________________________________

	spx DummyFont::advance( GlyphId glyph, spx size )
	{
		return 0;
	}

	//____ kerning() __________________________________________________________

	spx DummyFont::kerning( GlyphId left, GlyphId right, spx size )
	{
		return 0;
	}

	//____ glyphBitmap() ______________________________________________________

	bool DummyFont::glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
	{
		bitmap.pSurface = nullptr;
		return false;
	}
}
