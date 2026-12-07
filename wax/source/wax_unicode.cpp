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
#	include <wordbreak.h>
#	include <linebreak.h>
#	include <SheenBidi/SheenBidi.h>
#else
#	define WAX_HAS_UNIBREAK 0
#endif

#include <cstring>
#include <algorithm>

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

		//____ bidiLevels() _________________________________________________

		int bidiLevels( std::string_view paragraph, int baseLevel, uint8_t * pLevels )
		{
			int len = int(paragraph.size());

#if WAX_HAS_UNIBREAK
			if( len == 0 )
				return baseLevel < 0 ? 0 : baseLevel;

			SBCodepointSequence sequence = { SBStringEncodingUTF8, paragraph.data(), SBUInteger(len) };
			SBAlgorithmRef pAlgorithm = SBAlgorithmCreate(&sequence);

			SBLevel level = baseLevel < 0 ? SBLevelDefaultLTR : SBLevel(baseLevel);
			int paragraphLevel = -1;

			// SheenBidi ends a paragraph at any paragraph separator. We only split at newlines,
			// so take the next ones on at the level of the first.

			int ofs = 0;
			while( ofs < len )
			{
				SBParagraphRef pParagraph = SBAlgorithmCreateParagraph(pAlgorithm, ofs, len - ofs, level);
				if( !pParagraph )
					break;

				int length = int(SBParagraphGetLength(pParagraph));
				const SBLevel * pParagraphLevels = SBParagraphGetLevelsPtr(pParagraph);
				for( int i = 0 ; i < length ; i++ )
					pLevels[ofs + i] = pParagraphLevels[i];

				if( paragraphLevel < 0 )
				{
					paragraphLevel = SBParagraphGetBaseLevel(pParagraph);
					level = SBLevel(paragraphLevel);
				}

				SBParagraphRelease(pParagraph);
				ofs += std::max(length, 1);
			}

			SBAlgorithmRelease(pAlgorithm);
			return paragraphLevel < 0 ? 0 : paragraphLevel;
#else
			int level = baseLevel < 0 ? 0 : baseLevel;
			std::memset( pLevels, level, len );
			return level;
#endif
		}

		//____ firstStrongDirection() _______________________________________

		int firstStrongDirection( std::string_view text )
		{
#if WAX_HAS_UNIBREAK
			int ofs = 0;
			while( ofs < int(text.size()) )
			{
				SBBidiType type = SBCodepointGetBidiType( Utf8::decode(text, ofs) );
				if( type == SBBidiTypeL )
					return 0;
				if( type == SBBidiTypeR || type == SBBidiTypeAL )
					return 1;
			}
#endif
			return -1;
		}

		//____ scriptRuns() ___________________________________________________

		void scriptRuns( std::string_view text, std::vector<ScriptRun>& runs )
		{
			runs.clear();
			int len = int(text.size());
			if( len == 0 )
				return;

#if WAX_HAS_UNIBREAK
			SBCodepointSequence sequence = { SBStringEncodingUTF8, text.data(), SBUInteger(len) };
			SBScriptLocatorRef pLocator = SBScriptLocatorCreate();
			SBScriptLocatorLoadCodepoints(pLocator, &sequence);

			const SBScriptAgent * pAgent = SBScriptLocatorGetAgent(pLocator);
			while( SBScriptLocatorMoveNext(pLocator) )
			{
				int begin = int(pAgent->offset);
				int end = begin + int(pAgent->length);
				uint32_t tag = SBScriptGetUnicodeTag(pAgent->script);

				if( !runs.empty() && runs.back().script == tag )
					runs.back().end = end;
				else
					runs.push_back( { begin, end, tag } );
			}

			SBScriptLocatorRelease(pLocator);
#else
			runs.push_back( { 0, len, 0 } );
#endif
		}

		//____ isWordChar() _________________________________________________

		bool isWordChar( char32_t c )
		{
			if( c < 0x80 )
				return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';

#if WAX_HAS_UNIBREAK
			SBGeneralCategory gc = SBCodepointGetGeneralCategory(c);
			return SBGeneralCategoryIsLetter(gc) || SBGeneralCategoryIsMark(gc) || SBGeneralCategoryIsNumber(gc) || gc == SBGeneralCategoryPC;
#else
			return c != 0xA0 && c != 0x3000 && !(c >= 0x2000 && c <= 0x206F) && !(c >= 0x3000 && c <= 0x303F);
#endif
		}

		//____ isWrittenWithoutSpaces() _____________________________________

		// By the blocks of the scripts, leaving out their punctuation and digits. The same
		// with and without WAX_UNICODE_TEXT.

		bool isWrittenWithoutSpaces( char32_t c )
		{
			if( c < 0x0E01 )
				return false;

			if( c < 0x3000 )
				return (c >= 0x0E01 && c <= 0x0E4E)					// Thai
					|| (c >= 0x0E81 && c <= 0x0EDF && !(c >= 0x0ED0 && c <= 0x0ED9))		// Lao
					|| (c >= 0x1000 && c <= 0x103F) || (c >= 0x1050 && c <= 0x109F && !(c >= 0x1090 && c <= 0x1099))	// Myanmar
					|| (c >= 0x1780 && c <= 0x17D3) || c == 0x17D7 || c == 0x17DC || c == 0x17DD;		// Khmer

			return (c >= 0x3005 && c <= 0x3007)							// Iteration marks and ideographic zero
				|| (c >= 0x3041 && c <= 0x30FA) || (c >= 0x30FC && c <= 0x30FF)	// Hiragana, Katakana
				|| (c >= 0x3105 && c <= 0x312F) || (c >= 0x31A0 && c <= 0x31BF)	// Bopomofo
				|| (c >= 0x31F0 && c <= 0x31FF)								// Katakana extensions
				|| (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF)	// CJK ideographs
				|| (c >= 0xA9E0 && c <= 0xA9FE) || (c >= 0xAA60 && c <= 0xAA7F)	// Myanmar extensions
				|| (c >= 0xF900 && c <= 0xFAFF)								// CJK compatibility ideographs
				|| (c >= 0xFF66 && c <= 0xFF9F)								// Halfwidth Katakana
				|| (c >= 0x20000 && c <= 0x323AF);							// CJK ideographs, extensions B to H
		}

		//____ wordBoundaries() _______________________________________________

		void wordBoundaries( std::string_view text, uint8_t * pBoundaries )
		{
			int len = int(text.size());
			if( len == 0 )
				return;

#if WAX_HAS_UNIBREAK
			auto pBreaks = reinterpret_cast<char*>(pBoundaries);
			set_wordbreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), nullptr, pBreaks );

			for( int i = len-1 ; i > 0 ; i-- )
				pBoundaries[i] = pBreaks[i-1] == WORDBREAK_BREAK ? 1 : 0;
			pBoundaries[0] = 1;
#else
			std::memset( pBoundaries, 0, len );

			// Runs of word characters and of whitespace are words, other characters are words of their own.

			int prevKind = -1;
			int ofs = 0;
			while( ofs < len )
			{
				int beg = ofs;
				char32_t c = Utf8::decode(text, ofs);

				int kind = isWordChar(c) ? 0 : (c == ' ' || c == '\t' || c == 0xA0) ? 1 : 2;
				if( kind != prevKind || kind == 2 )
					pBoundaries[beg] = 1;
				prevKind = kind;
			}
#endif
		}

		//____ lineBreaks() ___________________________________________________

		void lineBreaks( std::string_view text, LineBreak * pBreaks, const char * pLanguage )
		{
			int len = int(text.size());
			if( len == 0 )
				return;

#if WAX_HAS_UNIBREAK
			static_assert( sizeof(LineBreak) == 1, "LineBreak must be one byte" );

			auto pRaw = reinterpret_cast<char*>(pBreaks);
			set_linebreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), pLanguage, pRaw );

			for( int i = len-1 ; i > 0 ; i-- )
			{
				char brk = pRaw[i-1];
				pBreaks[i] = brk == LINEBREAK_ALLOWBREAK ? LineBreak::Allowed : brk == LINEBREAK_MUSTBREAK ? LineBreak::Mandatory : LineBreak::None;
			}
			pBreaks[0] = LineBreak::None;
#else
			std::memset( pBreaks, 0, len );

			for( int i = 1 ; i < len ; i++ )
			{
				char prev = text[i-1];
				if( prev == '\n' )
					pBreaks[i] = LineBreak::Mandatory;
				else if( (prev == ' ' || prev == '\t') && text[i] != ' ' && text[i] != '\t' && text[i] != '\n' )
					pBreaks[i] = LineBreak::Allowed;
			}
#endif
		}

	}
} // namespace wax
