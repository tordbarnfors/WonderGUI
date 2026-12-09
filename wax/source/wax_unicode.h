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

namespace wax
{

	//____ Unicode ____________________________________________________________
	/**
		Text segmentation by the rules of Unicode, for UTF-8 text.

		Wax itself only has simple rules: a grapheme cluster is a codepoint with the
		combining marks, variation selectors and joiners that follow it in the most used
		blocks, lines break after spaces and tabs, words are runs of characters of the
		same kind (word, whitespace or other) and all text is left to right.

		The rules of Unicode come from the unicodetext extension, which has them from
		SheenBidi and libunibreak, and are used once installed with setRules():
		grapheme clusters and words by Unicode Standard Annex #29, line breaks by
		Annex #14 (also between ideographs and after hyphens), bidi by Annex #9 and
		scripts by Annex #24.

			Unicode::setRules( unicodeTextRules() );		// wax_unicodetext.h

		Boundaries are given as one byte per byte of the text, set to 1 where a
		new segment begins and 0 elsewhere, including the bytes inside a codepoint.
		The first byte always begins a segment.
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
		// Returns the level of the paragraph. Text without right-to-left characters or
		// directional controls gets level 0 at once, with or without the rules. Without
		// the rules all levels are that of the paragraph.

		int		bidiLevels( std::string_view paragraph, int baseLevel, uint8_t * pLevels );

		struct ScriptRun
		{
			int			begin;
			int			end;
			uint32_t	script;			// ISO 15924 tag in big endian, like ('A'<<24 | 'r'<<16 | 'a'<<8 | 'b'), 0 if not known.
		};

		// Splits text from the byte offset begin into runs of one script (UAX #24), with
		// punctuation and other common characters in the run around them. Writes at most
		// maxRuns and returns how many. Offsets are from the start of text, so to go on,
		// call again from the end of the last run. One run of script 0 without the rules.

		int		scriptRuns( std::string_view text, int begin, ScriptRun * pRuns, int maxRuns );

		// Direction of the first character of text with a direction of its own: 0 for left to
		// right, 1 for right to left, -1 if none has, as digits and punctuation, or without
		// the rules.

		int		firstStrongDirection( std::string_view text );

		//.____ Properties ________________________________________________

		bool	isDefaultIgnorable( char32_t codepoint );		// Displayed as nothing unless a font has a glyph for it (joiners, variation selectors, tags...).
		bool	isWordChar( char32_t codepoint );				// Letters, marks, numbers and connectors like '_', which make up words.
		bool	isWrittenWithoutSpaces( char32_t codepoint );	// Letters of scripts without spaces between words: Chinese, Japanese, Thai, Lao, Khmer, Myanmar.
		inline bool	isSpace( char32_t codepoint );				// Space separators (Zs), like space, no-break space and em space. Not tabs or line breaks.
		bool	mayBeRightToLeft( std::string_view text );		// Text has right-to-left characters or directional controls.

		//.____ Rules _____________________________________________________

		/**
			The rules of Unicode, as functions. The unicodetext extension gives them
			(unicodeTextRules()), and a plugin gets those of its host.
		*/

		struct Rules
		{
			void	(*graphemeBoundaries)( std::string_view text, uint8_t * pBoundaries );
			void	(*wordBoundaries)( std::string_view text, uint8_t * pBoundaries );
			void	(*lineBreaks)( std::string_view text, LineBreak * pBreaks, const char * pLanguage );
			int		(*bidiLevels)( std::string_view paragraph, int baseLevel, uint8_t * pLevels );
			int		(*scriptRuns)( std::string_view text, int begin, ScriptRun * pRuns, int maxRuns );
			int		(*strongDirection)( char32_t codepoint );		// 0 for left to right, 1 for right to left, -1 for none.
			bool	(*isWordChar)( char32_t codepoint );
		};

		void			setRules( const Rules * pRules );		// Null for the simple rules of Wax.
		const Rules *	rules();
		bool			hasUnicodeRules();						// True if rules are set.
	}

	//____ Unicode::isSpace() ________________________________________________

	inline bool Unicode::isSpace( char32_t c )
	{
		return	c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
				c == 0x202F || c == 0x205F || c == 0x3000;
	}

} // namespace wax
#endif //WAX_UNICODE_DOT_H
