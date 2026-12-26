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

#ifndef WG_FREETYPEFONT_DOT_H
#define WG_FREETYPEFONT_DOT_H
#pragma once

#include <wax_freetypefont.h>

#include <wg_wax.h>

//____ freetypefont __________________________________________________________
//
// Brings the Wax extension freetypefont into the wg namespace, so FreeTypeFont
// can be used as wg::FreeTypeFont.
//
// The project must also link the extension and FreeType, and have the
// extension's folder among its include paths.

namespace wg
{
	//____ wax_freetypefont.h ____________________________________________________

	using wax::FreeTypeFont_p;
	using wax::FreeTypeFont_wp;
	using wax::FreeTypeFont;
}

#endif //WG_FREETYPEFONT_DOT_H
