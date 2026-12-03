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
#ifndef WG_PLUGINBITMAPFONT_DOT_H
#define WG_PLUGINBITMAPFONT_DOT_H
#pragma once


#include <wg_pluginfont.h>
#include <wg_pluginsurface.h>
#include <wg_types.h>

namespace wg
{
	class	PluginBitmapFont;
	typedef	StrongPtr<PluginBitmapFont>	PluginBitmapFont_p;
	typedef	WeakPtr<PluginBitmapFont>		PluginBitmapFont_wp;

	class PluginBitmapFont : public PluginFont
	{
	public:


		//.____ Creation __________________________________________

		static PluginBitmapFont_p	create( wax_obj cBitmapFont ) { return PluginBitmapFont_p(new PluginBitmapFont(cBitmapFont)); }

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Glyphs ________________________________________________________

		bool		glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap ) override;


	private:
		PluginBitmapFont( wax_obj cFont );
		~PluginBitmapFont();
		
		PluginSurface_p		m_pSurface;
	};



} // namespace wg

#endif //WG_PLUGINBITMAPFONT_DOT_H
