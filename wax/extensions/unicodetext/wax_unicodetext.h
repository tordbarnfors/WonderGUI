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
#ifndef	WAX_UNICODETEXT_DOT_H
#define WAX_UNICODETEXT_DOT_H
#pragma once

#include <wax_unicode.h>

namespace wax
{
	/**
		The rules of Unicode for text: grapheme clusters, words and line breaks by
		libunibreak, bidi and scripts by SheenBidi. Install them before text is laid out:

			Unicode::setRules( unicodeTextRules() );

		The WonderApp frameworks do so. The two libraries add about 230 KB of code and
		tables, so Wax itself only has simple rules, see Unicode.
	*/

	const Unicode::Rules *	unicodeTextRules();

} // namespace wax
#endif //WAX_UNICODETEXT_DOT_H
