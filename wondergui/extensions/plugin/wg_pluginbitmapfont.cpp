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
#include <wg_pluginbitmapfont.h>
#include <wg_pluginsurface.h>

#include <cassert>

namespace wg
{

	const TypeInfo	PluginBitmapFont::TYPEINFO = { "PluginBitmapFont", &PluginFont::TYPEINFO };


	//____ constructor ____________________________________________________________

	PluginBitmapFont::PluginBitmapFont( wax_obj cBitmapFont ) : PluginFont(cBitmapFont, nullptr)
	{
		wax_obj surface = PluginCalls::bitmapFont->getBitmapFontSurface(cBitmapFont);
		
		// PluginBitmapFont doesn't support backup fonts.
		assert( PluginCalls::font->getBackupFont(cBitmapFont) == 0 );
		
		m_pSurface = PluginSurface::create(surface);
	}

	//____ Destructor _____________________________________________________________

	PluginBitmapFont::~PluginBitmapFont()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginBitmapFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ glyphBitmap() ____________________________________________________

	bool PluginBitmapFont::glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
	{
		wax_glyphBitmap	cBitmap;
		if( !PluginCalls::font->getGlyphBitmap(m_cFont, glyph, size, &cBitmap) )
		{
			bitmap.pSurface = nullptr;
			return false;
		}

		bitmap.bColor	= cBitmap.bColor;
		bitmap.rect		= * (RectSPX*) &cBitmap.rect;
		bitmap.bearingX	= cBitmap.bearingX;
		bitmap.bearingY	= cBitmap.bearingY;
		bitmap.pSurface	= m_pSurface;
		return true;
	}

} // namespace wg
