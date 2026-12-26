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
#include <wax_c_sysfont.h>
#include <wax_sysfont.h>

#include <type_traits>


using namespace wax;

wax_obj wax_createSysFont(wax_obj surfaceFactory, const wax_obj * pBackupFonts, int nbBackupFonts)
{
	SurfaceFactory * pFactory = surfaceFactory == nullptr ? nullptr : static_cast<SurfaceFactory*>(reinterpret_cast<Object*>(surfaceFactory) );

	std::vector<Font_p> backupFonts;
	for( int i = 0 ; i < nbBackupFonts ; i++ )
		backupFonts.push_back( static_cast<Font*>(reinterpret_cast<Object*>(pBackupFonts[i])) );

	auto pSysFont = SysFont::create( pFactory, backupFonts );
	if( !pSysFont )
		return nullptr;

	pSysFont->retain();
	return static_cast<Object*>(pSysFont);
}
