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
#include <wax_unicode.h>
#include <wax_utf8.h>

// The libraries are only in the include path when built with WAX_UNICODE_TEXT,
// see wax/CMakeLists.txt.

#if __has_include(<graphemebreak.h>)
#	define WAX_HAS_UNIBREAK 1
#	include <graphemebreak.h>
#else
#	define WAX_HAS_UNIBREAK 0
#endif

#include <cstring>

namespace wax
{
	namespace Unicode
	{

		//____ hasUnicodeRules() ______________________________________________

		bool hasUnicodeRules()
		{
			return WAX_HAS_UNIBREAK;
		}

		//____ isDefaultIgnorable() ___________________________________________

		// Default_Ignorable_Code_Point of DerivedCoreProperties.txt (Unicode 17).

		bool isDefaultIgnorable( char32_t c )
		{
			if( c < 0x00AD )
				return false;

			return	c == 0x00AD ||
					c == 0x034F ||
					c == 0x061C ||
					(c >= 0x115F && c <= 0x1160) ||
					(c >= 0x17B4 && c <= 0x17B5) ||
					(c >= 0x180B && c <= 0x180F) ||
					(c >= 0x200B && c <= 0x200F) ||
					(c >= 0x202A && c <= 0x202E) ||
					(c >= 0x2060 && c <= 0x206F) ||
					c == 0x3164 ||
					(c >= 0xFE00 && c <= 0xFE0F) ||
					c == 0xFEFF ||
					c == 0xFFA0 ||
					(c >= 0xFFF0 && c <= 0xFFF8) ||
					(c >= 0x1BCA0 && c <= 0x1BCA3) ||
					(c >= 0x1D173 && c <= 0x1D17A) ||
					(c >= 0xE0000 && c <= 0xE0FFF);
		}

#if !WAX_HAS_UNIBREAK

		//____ _extendsCluster() ______________________________________________

		// Codepoints that never begin a grapheme cluster, for the most used blocks only.

		static bool _extendsCluster( char32_t c )
		{
			return	(c >= 0x0300 && c <= 0x036F) ||		// Combining Diacritical Marks
					(c >= 0x1AB0 && c <= 0x1AFF) ||		// Combining Diacritical Marks Extended
					(c >= 0x1DC0 && c <= 0x1DFF) ||		// Combining Diacritical Marks Supplement
					(c >= 0x20D0 && c <= 0x20FF) ||		// Combining Diacritical Marks for Symbols
					(c >= 0xFE20 && c <= 0xFE2F) ||		// Combining Half Marks
					(c >= 0xFE00 && c <= 0xFE0F) ||		// Variation selectors
					(c >= 0x1F3FB && c <= 0x1F3FF) ||	// Emoji skin tone modifiers
					(c >= 0xE0020 && c <= 0xE007F) ||	// Tags
					c == 0x200C || c == 0x200D;			// Zero width non-joiner and joiner
		}
#endif

		//____ graphemeBoundaries() ___________________________________________

		void graphemeBoundaries( std::string_view text, uint8_t * pBoundaries )
		{
			int len = int(text.size());
			if( len == 0 )
				return;

#if WAX_HAS_UNIBREAK

			// libunibreak tells for each byte if there is a break after it.

			auto pBreaks = reinterpret_cast<char*>(pBoundaries);
			set_graphemebreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), nullptr, pBreaks );

			for( int i = len-1 ; i > 0 ; i-- )
				pBoundaries[i] = pBreaks[i-1] == GRAPHEMEBREAK_BREAK ? 1 : 0;
			pBoundaries[0] = 1;
#else
			std::memset( pBoundaries, 0, len );

			bool bAfterJoiner = false;
			int ofs = 0;
			while( ofs < len )
			{
				int beg = ofs;
				char32_t c = Utf8::decode(text, ofs);

				if( beg == 0 || (!_extendsCluster(c) && !bAfterJoiner) )
					pBoundaries[beg] = 1;

				bAfterJoiner = (c == 0x200D);
			}
#endif
		}

	}
} // namespace wax
