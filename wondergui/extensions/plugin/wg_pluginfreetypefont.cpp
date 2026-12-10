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
#include <wg_pluginfreetypefont.h>
#include <wg_pluginsurface.h>
#include <wg_pluginbitmapfont.h>

#include <cstring>

namespace wg
{

	const TypeInfo	PluginFreeTypeFont::TYPEINFO = { "PluginFreeTypeFont", &PluginFont::TYPEINFO };


	//____ create() ___________________________________________________________

	// The backup fonts of the font are wrapped too, with the same cache, as fallback
	// is done on this side. Their own backup fonts are not used, so they are wrapped
	// without them. A BitmapFont has its glyphs in a surface of its own.

	PluginFreeTypeFont_p PluginFreeTypeFont::create(wax_obj cFreeTypeFont, PluginBitmapCache* pCache) 
	{
		std::vector<Font_p> backupFonts;

		int nbBackupFonts = PluginCalls::font->nbBackupFonts(cFreeTypeFont);
		for( int i = 0 ; i < nbBackupFonts ; i++ )
		{
			wax_obj cBackupFont = PluginCalls::font->getBackupFontAt(cFreeTypeFont, i);
			const wax_typeInfo * pType = PluginCalls::object->getTypeInfo(cBackupFont);
			if( pType && std::strcmp(pType->className, "BitmapFont") == 0 )
				backupFonts.push_back( PluginBitmapFont::create(cBackupFont) );
			else
				backupFonts.push_back( PluginFreeTypeFont_p(new PluginFreeTypeFont(cBackupFont, pCache, {})) );
		}

		return PluginFreeTypeFont_p(new PluginFreeTypeFont(cFreeTypeFont, pCache, backupFonts));
	}

	//____ constructor ____________________________________________________________

	PluginFreeTypeFont::PluginFreeTypeFont( wax_obj cFreeTypeFont, PluginBitmapCache * pCache, const std::vector<Font_p>& backupFonts ) : PluginFont(cFreeTypeFont, backupFonts)
	{
		m_pCache = pCache;
	}

	//____ destructor _____________________________________________________________

	PluginFreeTypeFont::~PluginFreeTypeFont()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& PluginFreeTypeFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _glyphBitmap() ________________________________________________

	bool PluginFreeTypeFont::_glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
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
		bitmap.pSurface	= m_pCache->wrapperSurface(cBitmap.surface);
		return bitmap.pSurface != nullptr;
	}

} // namespace wg
