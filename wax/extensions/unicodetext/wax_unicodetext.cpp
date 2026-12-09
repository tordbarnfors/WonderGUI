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
#include <wax_unicodetext.h>
#include <wax_utf8.h>

#include <graphemebreak.h>
#include <wordbreak.h>
#include <linebreak.h>
#include <SheenBidi/SheenBidi.h>

#include <algorithm>

namespace wax
{
	namespace
	{
		//____ graphemeBoundaries() ___________________________________________

		void graphemeBoundaries( std::string_view text, uint8_t * pBoundaries )
		{
			int len = int(text.size());
			if( len == 0 )
				return;

			// libunibreak tells for each byte if there is a break after it.

			auto pBreaks = reinterpret_cast<char*>(pBoundaries);
			set_graphemebreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), nullptr, pBreaks );

			for( int i = len-1 ; i > 0 ; i-- )
				pBoundaries[i] = pBreaks[i-1] == GRAPHEMEBREAK_BREAK ? 1 : 0;
			pBoundaries[0] = 1;
		}

		//____ wordBoundaries() _______________________________________________

		void wordBoundaries( std::string_view text, uint8_t * pBoundaries )
		{
			int len = int(text.size());
			if( len == 0 )
				return;

			auto pBreaks = reinterpret_cast<char*>(pBoundaries);
			set_wordbreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), nullptr, pBreaks );

			for( int i = len-1 ; i > 0 ; i-- )
				pBoundaries[i] = pBreaks[i-1] == WORDBREAK_BREAK ? 1 : 0;
			pBoundaries[0] = 1;
		}

		//____ lineBreaks() ___________________________________________________

		void lineBreaks( std::string_view text, Unicode::LineBreak * pBreaks, const char * pLanguage )
		{
			using Unicode::LineBreak;

			int len = int(text.size());
			if( len == 0 )
				return;

			static_assert( sizeof(LineBreak) == 1, "LineBreak must be one byte" );

			auto pRaw = reinterpret_cast<char*>(pBreaks);
			set_linebreaks_utf8( reinterpret_cast<const utf8_t*>(text.data()), text.size(), pLanguage, pRaw );

			for( int i = len-1 ; i > 0 ; i-- )
			{
				char brk = pRaw[i-1];
				pBreaks[i] = brk == LINEBREAK_ALLOWBREAK ? LineBreak::Allowed : brk == LINEBREAK_MUSTBREAK ? LineBreak::Mandatory : LineBreak::None;
			}
			pBreaks[0] = LineBreak::None;
		}

		//____ bidiLevels() _________________________________________________

		int bidiLevels( std::string_view paragraph, int baseLevel, uint8_t * pLevels )
		{
			int len = int(paragraph.size());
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
		}

		//____ scriptRuns() ___________________________________________________

		int scriptRuns( std::string_view text, int begin, Unicode::ScriptRun * pRuns, int maxRuns )
		{
			int len = int(text.size());
			if( begin >= len || maxRuns <= 0 )
				return 0;

			SBCodepointSequence sequence = { SBStringEncodingUTF8, text.data() + begin, SBUInteger(len - begin) };
			SBScriptLocatorRef pLocator = SBScriptLocatorCreate();
			SBScriptLocatorLoadCodepoints(pLocator, &sequence);

			int nbRuns = 0;
			const SBScriptAgent * pAgent = SBScriptLocatorGetAgent(pLocator);
			while( SBScriptLocatorMoveNext(pLocator) )
			{
				int runBegin = begin + int(pAgent->offset);
				int runEnd = runBegin + int(pAgent->length);
				uint32_t tag = SBScriptGetUnicodeTag(pAgent->script);

				if( nbRuns > 0 && pRuns[nbRuns-1].script == tag )
					pRuns[nbRuns-1].end = runEnd;
				else if( nbRuns < maxRuns )
					pRuns[nbRuns++] = { runBegin, runEnd, tag };
				else
					break;
			}

			SBScriptLocatorRelease(pLocator);
			return nbRuns;
		}

		//____ strongDirection() ______________________________________________

		int strongDirection( char32_t c )
		{
			SBBidiType type = SBCodepointGetBidiType(c);
			if( type == SBBidiTypeL )
				return 0;
			if( type == SBBidiTypeR || type == SBBidiTypeAL )
				return 1;
			return -1;
		}

		//____ isWordChar() _________________________________________________

		bool isWordChar( char32_t c )
		{
			if( c < 0x80 )
				return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';

			SBGeneralCategory gc = SBCodepointGetGeneralCategory(c);
			return SBGeneralCategoryIsLetter(gc) || SBGeneralCategoryIsMark(gc) || SBGeneralCategoryIsNumber(gc) || gc == SBGeneralCategoryPC;
		}

		const Unicode::Rules	c_rules = { graphemeBoundaries, wordBoundaries, lineBreaks, bidiLevels, scriptRuns, strongDirection, isWordChar };
	}

	//____ unicodeTextRules() _________________________________________________

	const Unicode::Rules * unicodeTextRules()
	{
		return &c_rules;
	}

} // namespace wax
