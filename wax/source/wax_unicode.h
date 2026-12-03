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

		//.____ Properties ________________________________________________

		bool	isDefaultIgnorable( char32_t codepoint );		// Displayed as nothing unless a font has a glyph for it (joiners, variation selectors, tags...).
		bool	isWordChar( char32_t codepoint );				// Letters, marks, numbers and connectors like '_', which make up words.

		//.____ Misc ______________________________________________________

		bool	hasUnicodeRules();								// True if built with WAX_UNICODE_TEXT.
	}

} // namespace wax
#endif //WAX_UNICODE_DOT_H
