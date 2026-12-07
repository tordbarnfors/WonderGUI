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
#ifndef	WAX_UNICODE_DOT_H
#define WAX_UNICODE_DOT_H
#pragma once

#include <string_view>
#include <cstdint>
#include <vector>

namespace wax
{

	//____ Unicode ____________________________________________________________
	/**
		Text segmentation by the rules of Unicode, for UTF-8 text.

		Built with WAX_UNICODE_TEXT (the default) this follows Unicode Standard
		Annex #29 through libunibreak. Without it, as for the smallest targets, a
		grapheme cluster is a codepoint together with the combining marks,
		variation selectors and joiners that follow it in the most used blocks.

		Boundaries are given as one byte per byte of the text, set to 1 where a
		new segment begins and 0 elsewhere, including the bytes inside a codepoint.
		The first byte always begins a segment.

		Line breaks follow Unicode Standard Annex #14 with WAX_UNICODE_TEXT, so
		lines can also break between ideographs and after hyphens. Without it they
		only break after spaces and tabs. Words follow Annex #29, or are runs of
		characters of the same kind (word, whitespace or other) without it.
	*/

	namespace Unicode
	{
		//.____ Segmentation ______________________________________________

		enum class LineBreak : uint8_t
		{
			None = 0,			// No line may begin here.
			Allowed,			// A line may begin here.
			Mandatory			// A line begins here, after a line separator.
		};

		void	graphemeBoundaries( std::string_view text, uint8_t * pBoundaries );
		void	wordBoundaries( std::string_view text, uint8_t * pBoundaries );
		void	lineBreaks( std::string_view text, LineBreak * pBreaks, const char * pLanguage = nullptr );	// For each byte: if a line may begin there.

		//.____ Bidi and scripts __________________________________________

		// Embedding levels of Unicode Standard Annex #9, one for each byte of a paragraph.
		// Even levels are left to right, odd right to left. baseLevel is 0 or 1, or -1 to
		// take it from the first strong character, left to right if there is none.
		// Returns the level of the paragraph. Without WAX_UNICODE_TEXT all levels are that
		// of the paragraph.

		int		bidiLevels( std::string_view paragraph, int baseLevel, uint8_t * pLevels );

		struct ScriptRun
		{
			int			begin;
			int			end;
			uint32_t	script;			// ISO 15924 tag in big endian, like ('A'<<24 | 'r'<<16 | 'a'<<8 | 'b'), 0 if not known.
		};

		// Splits text into runs of one script (UAX #24), with punctuation and other common
		// characters in the run around them. One run of script 0 without WAX_UNICODE_TEXT.

		void	scriptRuns( std::string_view text, std::vector<ScriptRun>& runs );

		// Direction of the first character of text with a direction of its own: 0 for left to
		// right, 1 for right to left, -1 if none has, as digits and punctuation, or without
		// WAX_UNICODE_TEXT.

		int		firstStrongDirection( std::string_view text );

		//.____ Properties ________________________________________________

		bool	isDefaultIgnorable( char32_t codepoint );		// Displayed as nothing unless a font has a glyph for it (joiners, variation selectors, tags...).
		bool	isWordChar( char32_t codepoint );				// Letters, marks, numbers and connectors like '_', which make up words.
		bool	isWrittenWithoutSpaces( char32_t codepoint );	// Letters of scripts without spaces between words: Chinese, Japanese, Thai, Lao, Khmer, Myanmar.
		inline bool	isSpace( char32_t codepoint );				// Space separators (Zs), like space, no-break space and em space. Not tabs or line breaks.

		//.____ Misc ______________________________________________________

		bool	hasUnicodeRules();								// True if built with WAX_UNICODE_TEXT.
	}

	//____ Unicode::isSpace() ________________________________________________

	inline bool Unicode::isSpace( char32_t c )
	{
		return	c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
				c == 0x202F || c == 0x205F || c == 0x3000;
	}

} // namespace wax
#endif //WAX_UNICODE_DOT_H
