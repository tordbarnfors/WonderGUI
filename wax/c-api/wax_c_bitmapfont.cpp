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
#include <wax_c_bitmapfont.h>
#include <wax_bitmapfont.h>

using namespace wax;

inline BitmapFont* getPtr(wax_obj obj) {
	return static_cast<BitmapFont*>(reinterpret_cast<Object*>(obj));
}


wax_obj wax_createBitmapFont( wax_obj surface, char * pGlyphSpec, const wax_obj * pBackupFonts, int nbBackupFonts )
{
	auto pSurface = static_cast<Surface*>(reinterpret_cast<Object*>(surface));

	std::vector<Font_p> backupFonts;
	for( int i = 0 ; i < nbBackupFonts ; i++ )
		backupFonts.push_back( static_cast<Font*>(reinterpret_cast<Object*>(pBackupFonts[i])) );

	auto p = BitmapFont::create(pSurface, pGlyphSpec, backupFonts );
	if( !p )
		return nullptr;

	p->retain();
	return static_cast<Object*>(p.rawPtr());
}


wax_obj wax_getBitmapFontSurface( wax_obj font )
{
	auto pSurface = getPtr(font)->surface();
	return static_cast<Object*>(pSurface.rawPtr());
}

