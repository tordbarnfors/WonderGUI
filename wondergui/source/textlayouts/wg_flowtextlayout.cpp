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
#include <wg_flowtextlayout.h>
#include <wg_textstyle.h>
#include <wax_device.h>
#include <wg_base.h>
#include <wax_utf8.h>
#include <wg_util.h>

#include <algorithm>
#include <climits>
#include <wax_unicode.h>

namespace wg
{
	using namespace Util;

	const TypeInfo FlowTextLayout::TYPEINFO = { "FlowTextLayout", &TextLayout::TYPEINFO };

	static const char32_t c_ellipsisCode		= 0x2026;		// Unicode HORIZONTAL ELLIPSIS.
	static const char32_t c_legacyEllipsisCode	= 0xE018;		// Ellipsis in private use area of WonderGUI's own fonts.
	static const char32_t c_missingGlyphCode	= 0x25A1;		// Unicode WHITE SQUARE.

	//____ Cursor _____________________________________________________________
	/*
		Keeps track of the style and font in effect at a position of the text. This
		is the only place where styles of runs are resolved, so shaping, layout and
		rendering always agree.

		Usage: moveTo() a position, or seek() forward to one, then sync(). sync()
		applies the style for the current position and skips hidden runs.
	*/

	class FlowTextLayout::Cursor
	{
	public:
		Cursor( const FlowTextLayout * pLayout, const TextItem * pText, const TextData * pData, int scale, State state )
			: m_runs(pData->markup.runs), m_scale(scale), m_state(state)
		{
			pLayout->_baseStyle(pText)->exportAttr( state, &m_baseAttr, scale );
		}

		void moveTo( int ofs )
		{
			m_pos = ofs;
			m_styleEnd = -1;							// Force sync() to resolve style.

			auto it = std::upper_bound( m_runs.begin(), m_runs.end(), ofs, [](int ofs, const Run& run) { return ofs < run.end; } );
			m_runIdx = int(it - m_runs.begin());
		}

		// Moves forward to ofs, or to it with moveTo() if it is behind us.

		bool seek( int ofs )
		{
			if( ofs < m_pos )
				moveTo(ofs);
			else
				m_pos = ofs;

			return sync();
		}

		// Returns true if style changed.

		bool sync()
		{
			bool bChanged = false;

			while( m_pos >= m_styleEnd )
			{
				int nbRuns = int(m_runs.size());
				while( m_runIdx < nbRuns && m_runs[m_runIdx].end <= m_pos )
					m_runIdx++;

				const Run * pRun = nullptr;
				if( m_runIdx < nbRuns && m_runs[m_runIdx].begin <= m_pos )
				{
					pRun = &m_runs[m_runIdx];
					m_styleEnd = pRun->end;

					if( pRun->bHidden )
					{
						m_pos = pRun->end;
						continue;
					}
				}
				else
					m_styleEnd = m_runIdx < nbRuns ? m_runs[m_runIdx].begin : INT_MAX;

				if( pRun != m_pRun || !m_bInitialized )
				{
					TextAttr attr = m_baseAttr;
					if( pRun )
					{
						for( int i = 0 ; i < pRun->nbStyles ; i++ )
							pRun->styles[i]->addToAttr( m_state, &attr, m_scale );
					}

					if( attr.pFont != m_attr.pFont || attr.size != m_attr.size || !m_bInitialized )
						m_metrics = attr.pFont->metrics(attr.size);

					m_attr = attr;
					m_pRun = pRun;
					m_bInitialized = true;
					bChanged = true;
				}
			}
			return bChanged;
		}

		int					pos() const { return m_pos; }
		const TextAttr&		attr() const { return m_attr; }
		const FontMetrics&	metrics() const { return m_metrics; }		// Metrics of the font in effect.

	private:
		const std::vector<Run>&	m_runs;
		int						m_scale;
		State					m_state;

		TextAttr				m_baseAttr;
		TextAttr				m_attr;
		FontMetrics				m_metrics;
		const Run *				m_pRun = nullptr;
		bool					m_bInitialized = false;

		int						m_pos = 0;
		int						m_runIdx = 0;
		int						m_styleEnd = -1;
	};

	//____ ClusterWalker ______________________________________________________
	/*
		Steps through the shaped text cluster by cluster: the glyphs of characters
		that are shaped together, or a tab. Clusters are visited in the order of the
		text and only cover characters that are displayed.
	*/

	class FlowTextLayout::ClusterWalker
	{
	public:
		ClusterWalker( const Shaping& shaping ) : m_shaping(shaping) {}

		// Moves to the first cluster at or after ofs.

		void seek( int ofs )
		{
			auto& segments = m_shaping.segments;
			auto it = std::upper_bound( segments.begin(), segments.end(), ofs, [](int ofs, const Segment& seg) { return ofs < seg.end; } );
			m_segIdx = int(it - segments.begin());

			if( m_segIdx < int(segments.size()) )
			{
				const Segment& seg = segments[m_segIdx];
				m_glyphIdx = seg.firstGlyph;
				if( !seg.bTab && !seg.bSubstitute )
				{
					while( m_glyphIdx < seg.endGlyph && m_shaping.glyphs[m_glyphIdx].cluster < ofs )
						m_glyphIdx++;
				}
			}
			_load();
		}

		void next()
		{
			m_glyphIdx = m_nextGlyph;
			_load();
		}

		bool		valid() const { return pSegment != nullptr; }

		int					begin = 0;			// Byte offset of first character of cluster.
		int					end = 0;			// Byte offset following the cluster.
		int					firstGlyph = 0;
		int					endGlyph = 0;
		spx					advance = 0;		// Sum of the advances of the glyphs. 0 for tabs.
		const Segment *		pSegment = nullptr;

	private:

		void _load()
		{
			auto& segments = m_shaping.segments;
			int nbSegments = int(segments.size());

			while( m_segIdx < nbSegments )
			{
				const Segment& seg = segments[m_segIdx];

				if( seg.bTab )
				{
					if( m_glyphIdx == seg.firstGlyph )
					{
						begin = seg.begin;
						end = seg.end;
						firstGlyph = endGlyph = seg.firstGlyph;			// No glyphs.
						advance = 0;
						pSegment = &seg;
						m_nextGlyph = -1;								// Tab visited, next() moves on.
						return;
					}
				}
				else if( m_glyphIdx < seg.endGlyph )
				{
					const ShapedGlyph * pGlyphs = m_shaping.glyphs.data();

					firstGlyph = m_glyphIdx;
					endGlyph = m_glyphIdx;
					advance = 0;

					int cluster = pGlyphs[firstGlyph].cluster;
					while( endGlyph < seg.endGlyph && (seg.bSubstitute || pGlyphs[endGlyph].cluster == cluster) )
						advance += pGlyphs[endGlyph++].advance;

					begin = seg.bSubstitute ? seg.begin : cluster;
					end = endGlyph < seg.endGlyph ? pGlyphs[endGlyph].cluster : seg.end;
					pSegment = &seg;
					m_nextGlyph = endGlyph;
					return;
				}

				m_segIdx++;
				if( m_segIdx < nbSegments )
					m_glyphIdx = segments[m_segIdx].firstGlyph;
			}

			pSegment = nullptr;
		}

		const Shaping&	m_shaping;
		int				m_segIdx = 0;
		int				m_glyphIdx = 0;
		int				m_nextGlyph = 0;
	};


	//____ constructor _____________________________________________________________

	FlowTextLayout::FlowTextLayout(const Settings& bp)
	{
		m_pCaret				= bp.caret;
		m_alignX				= bp.alignX;
		m_alignY				= bp.alignY;

		m_selectionBackBlend	= bp.selectionBackBlend;
		m_selectionBackColor	= bp.selectionBackColor;
		m_selectionCharBlend	= bp.selectionCharBlend;
		m_selectionCharColor	= bp.selectionCharColor;

		m_softLineSpacing		= bp.lineSpacing;
		m_hardLineSpacing		= bp.lineSpacing + bp.paragraphSpacing;
		m_bAutoEllipsis			= bp.autoEllipsis;
		m_direction				= bp.direction;

		m_bLineWrap				= bp.wrap;
		m_tabWidth				= bp.tabWidth;
	}

	//____ Destructor ______________________________________________________________

	FlowTextLayout::~FlowTextLayout()
	{
		if( m_bReceivingUpdates )
		{
			Base::_stopReceiveUpdates(this);
			m_bReceivingUpdates = false;
		}
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& FlowTextLayout::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ addText() _________________________________________________________

	void FlowTextLayout::addText( TextItem * pText )
	{
		auto pData = new TextData();
		_setTextDataBlock(pText, pData);

		_parse( _text(pText), pData->markup );

		int scale = _scale(pText);
		State state = _state(pText);

		_shape( pText, pData, scale, state, pData->shaping );

		if( m_bLineWrap )
		{
			pData->defaultSize = _layoutLines( pText, pData, pData->shaping, -1, &pData->defaultLines );
			pData->textSize = _layoutLines( pText, pData, pData->shaping, _size(pText).w, &pData->lines );
		}
		else
		{
			pData->defaultSize = _layoutLines( pText, pData, pData->shaping, -1, &pData->lines );
			pData->textSize = pData->defaultSize;
		}
		pData->scaleUsed = scale;

		_requestTextResize(pText);
	}

	//____ removeText() _________________________________________________________

	void FlowTextLayout::removeText( TextItem * pText )
	{
		delete _data(pText);
		_setTextDataBlock(pText, nullptr);

		if( pText == m_pFocusedText )
		{
			m_pFocusedText = nullptr;
			if( m_bReceivingUpdates )
			{
				Base::_stopReceiveUpdates(this);
				m_bReceivingUpdates = false;
			}
		}
	}

	//____ didMoveText() _________________________________________________________

	void FlowTextLayout::didMoveText(TextItem* pFrom, TextItem* pTo)
	{
		if( m_pFocusedText == pFrom )
			m_pFocusedText = pTo;
	}

	//____ _parse() ___________________________________________________________

	void FlowTextLayout::_parse( const std::string& text, Markup& markup ) const
	{
		// Plain text, nothing to do.
	}

	//____ _sameShaping() _____________________________________________________

	// True if text in the two styles can be shaped together: same font, size, features
	// and language.

	static bool _sameShaping( const TextAttr& a, const TextAttr& b )
	{
		if( a.pFont != b.pFont || a.size != b.size || a.nbFeatures != b.nbFeatures || a.language != b.language )
			return false;

		for( int i = 0 ; i < a.nbFeatures ; i++ )
			if( a.features[i].tag != b.features[i].tag || a.features[i].value != b.features[i].value )
				return false;

		return true;
	}

	//____ _shape() ___________________________________________________________
	/*
		Shapes the text into segments of glyphs. The text is split where the font, its
		size, its features or the language change, at hidden and substituted runs and at
		control characters.
		Each part is shaped with fallback, giving a segment for each font used.

		Styles that change none of those, like colors, don't split the text,
		so letters of a word in different colors are still shaped together.
	*/

	void FlowTextLayout::_shape( const TextItem * pText, const TextData * pData, int scale, State state, Shaping& shaping ) const
	{
		shaping.clear();
		shaping.scale = scale;
		shaping.state = state;

		_shapeRegion( pText, pData, scale, state, 0, _length(pText), shaping );
	}

	//____ _shapeRegion() _____________________________________________________
	/*
		Shapes the paragraphs from begin to end and appends them to shaping: segments,
		glyphs, the flags of each byte and the paragraphs with their levels. begin is the
		beginning of a paragraph and end is the newline that ends one, or the end of the
		text. Nothing in a paragraph depends on the text outside it.
	*/

	void FlowTextLayout::_shapeRegion( const TextItem * pText, const TextData * pData, int scale, State state, int regionBegin, int regionEnd, Shaping& shaping ) const
	{
		const std::string& text = _text(pText);
		int len = int(text.size());
		int regionLen = regionEnd - regionBegin;

		std::string_view region = std::string_view(text).substr(regionBegin, regionLen);

		// Where graphemes, words and lines may begin. Hidden markup takes part, which may
		// make a line break or word boundary more or less next to it.

		size_t flagsBase = shaping.charFlags.size();
		shaping.charFlags.resize( flagsBase + regionLen, 0 );
		uint8_t * pFlags = shaping.charFlags.data() + flagsBase;

		if( regionLen > 0 )
		{
			std::vector<uint8_t> boundaries( regionLen );

			Unicode::graphemeBoundaries( region, boundaries.data() );
			for( int i = 0 ; i < regionLen ; i++ )
				if( boundaries[i] )
					pFlags[i] |= c_graphemeStart;

			Unicode::wordBoundaries( region, boundaries.data() );
			for( int i = 0 ; i < regionLen ; i++ )
				if( boundaries[i] )
					pFlags[i] |= c_wordStart;

			const std::string& language = _baseStyle(pText)->language();

			auto pBreaks = reinterpret_cast<Unicode::LineBreak*>(boundaries.data());
			Unicode::lineBreaks( region, pBreaks, language.empty() ? nullptr : language.c_str() );
			for( int i = 0 ; i < regionLen ; i++ )
				if( pBreaks[i] != Unicode::LineBreak::None )
					pFlags[i] |= c_lineBreak;

			if( regionBegin > 0 )
				pFlags[0] |= c_lineBreak;				// After a newline.
		}

		// Paragraphs and their bidi levels. Newlines of substituted runs don't end a paragraph,
		// as they are displayed as their substitute.

		auto nextNewline = [&]( int ofs )
		{
			auto nl = text.find('\n', ofs);
			while( nl != std::string::npos )
			{
				const Run * pRun = _runAt(pData, int(nl));
				if( !pRun || !pRun->substitute )
					break;
				nl = text.find('\n', pRun->end);
			}
			return nl == std::string::npos ? len : int(nl);
		};

		std::vector<uint8_t> regionLevels( regionLen );
		auto levels = [&]( int ofs ) -> uint8_t& { return regionLevels[ofs - regionBegin]; };

		int baseLevel = m_direction == TextDirection::LeftToRight ? 0 : m_direction == TextDirection::RightToLeft ? 1 : -1;
		size_t firstParagraph = shaping.paragraphs.size();

		int paragraphBegin = regionBegin;
		while( true )
		{
			int paragraphEnd = std::min( nextNewline(paragraphBegin), regionEnd );

			int level = Unicode::bidiLevels( std::string_view(text).substr(paragraphBegin, paragraphEnd - paragraphBegin), baseLevel,
											 regionLevels.data() + (paragraphBegin - regionBegin) );
			shaping.paragraphs.push_back( { paragraphBegin, uint8_t(level) } );

			if( paragraphEnd >= regionEnd )
				break;

			levels(paragraphEnd) = uint8_t(level);
			paragraphBegin = paragraphEnd + 1;
		}

		auto paragraphLevel = [&]( int ofs )
		{
			auto begin = shaping.paragraphs.begin() + firstParagraph;
			auto it = std::upper_bound( begin, shaping.paragraphs.end(), ofs, [](int ofs, const std::pair<int,uint8_t>& p) { return ofs < p.first; } );
			return it == begin ? uint8_t(0) : (it-1)->second;
		};

		// Runs of one script, fetched a few at a time as the text is shaped in order.

		Unicode::ScriptRun	scripts[16];
		int					nbScripts = 0;
		int					scriptIdx = 0;

		auto scriptAt = [&]( int ofs, int& runEnd ) -> uint32_t
		{
			while( true )
			{
				while( scriptIdx < nbScripts && scripts[scriptIdx].end + regionBegin <= ofs )
					scriptIdx++;

				if( scriptIdx < nbScripts )
					break;

				int from = nbScripts > 0 ? scripts[nbScripts-1].end : 0;
				nbScripts = Unicode::scriptRuns( region, from, scripts, 16 );
				scriptIdx = 0;
				if( nbScripts == 0 )
				{
					runEnd = regionEnd;
					return 0;
				}
			}

			const Unicode::ScriptRun& run = scripts[scriptIdx];
			if( run.begin + regionBegin > ofs )
			{
				runEnd = run.begin + regionBegin;
				return 0;
			}
			runEnd = run.end + regionBegin;
			return run.script;
		};

		TextAttr baseAttr;
		_baseStyle(pText)->exportAttr( state, &baseAttr, scale );

		auto addSegment = [&]( int begin, int end, int firstGlyph, int endGlyph, Font * pFont, const TextAttr& attr, const FontMetrics& metrics, uint8_t level )
		{
			Segment seg;
			seg.level = level;
			seg.begin = begin;
			seg.end = end;
			seg.firstGlyph = firstGlyph;
			seg.endGlyph = endGlyph;
			seg.pFont = pFont;
			seg.size = attr.size;
			seg.ascend = metrics.ascend;
			seg.descend = metrics.descend;
			seg.lineGap = metrics.lineGap;
			seg.whitespaceAdvance = metrics.whitespaceAdvance;
			shaping.segments.push_back(seg);
			return &shaping.segments.back();
		};

		// Shapes text from begin to end, which has no control characters and is of one level and
		// script, as one segment per font. Glyphs of right-to-left text are stored in the order
		// of the text.

		auto shapeRange = [&]( std::string_view shapeText, int begin, int end, int clusterBase, const TextAttr& attr, const FontMetrics& metrics,
								uint8_t level, uint32_t script )
		{
			if( end <= begin )
				return;

			ShapeSpec spec;
			spec.text = shapeText;
			spec.begin = begin;
			spec.end = end;
			spec.size = attr.size;
			spec.bRightToLeft = (level & 1) != 0;
			spec.script = script;
			spec.nbFeatures = attr.nbFeatures;
			spec.pFeatures = attr.features;
			spec.language = attr.language.empty() ? nullptr : attr.language.c_str();

			// The glyphs go straight into the shaping, a segment for each font. Room for a glyph
			// per byte is usually enough, else more is had in more calls.

			int		first = int(shaping.glyphs.size());
			size_t	firstSegment = shaping.segments.size();
			int		room = std::max( 16, end - begin );

			ShapeCursor	cursor;
			GlyphChunk	chunk;

			while( true )
			{
				size_t at = shaping.glyphs.size();
				shaping.glyphs.resize( at + room );
				bool bMore = attr.pFont->shapeWithFallback( spec, cursor, shaping.glyphs.data() + at, room, chunk );
				shaping.glyphs.resize( at + chunk.nbGlyphs );
				if( !bMore )
					break;

				// More glyphs of the same characters go on with their segment.

				if( shaping.segments.size() > firstSegment )
				{
					Segment& last = shaping.segments.back();
					if( last.pFont == chunk.pFont && last.begin == chunk.begin + clusterBase && last.end == chunk.end + clusterBase )
					{
						last.endGlyph += chunk.nbGlyphs;
						continue;
					}
				}

				// Glyphs of a fallback font make room for themselves in the line by the ascend and
				// descend of their font, like the deep letters of Arabic in English text. The gap
				// between lines stays that of the style.

				int glyphBegin = int(at);
				int glyphEnd = glyphBegin + chunk.nbGlyphs;

				if( chunk.pFont && chunk.pFont != attr.pFont )
				{
					FontMetrics runMetrics = metrics;
					FontMetrics fallback = chunk.pFont->metrics(attr.size);
					runMetrics.ascend = fallback.ascend;
					runMetrics.descend = fallback.descend;
					addSegment( chunk.begin + clusterBase, chunk.end + clusterBase, glyphBegin, glyphEnd, chunk.pFont, attr, runMetrics, level );
				}
				else
					addSegment( chunk.begin + clusterBase, chunk.end + clusterBase, glyphBegin, glyphEnd, chunk.pFont, attr, metrics, level );
			}

			// Glyphs of right-to-left text came last first, as displayed. Store them, and their
			// segments, in the order of the text.

			if( spec.bRightToLeft )
			{
				int last = int(shaping.glyphs.size()) - 1;
				std::reverse( shaping.glyphs.begin() + first, shaping.glyphs.end() );
				std::reverse( shaping.segments.begin() + firstSegment, shaping.segments.end() );
				for( size_t i = firstSegment ; i < shaping.segments.size() ; i++ )
				{
					Segment& seg = shaping.segments[i];
					int newBegin = first + (last - (seg.endGlyph - 1));
					int newEnd = first + (last - seg.firstGlyph) + 1;
					seg.firstGlyph = newBegin;
					seg.endGlyph = newEnd;
				}
			}

			if( clusterBase != 0 )
			{
				for( int i = first ; i < int(shaping.glyphs.size()) ; i++ )
					shaping.glyphs[i].cluster += clusterBase;
			}
		};

		// Shapes text from begin to end, which has no control characters, split where the
		// bidi level or the script changes.

		auto shapeText = [&]( int begin, int end, const TextAttr& attr, const FontMetrics& metrics )
		{
			int pos = begin;
			while( pos < end )
			{
				int scriptEnd;
				uint32_t script = scriptAt( pos, scriptEnd );
				int subEnd = std::min( end, scriptEnd );

				uint8_t level = levels(pos);
				int i = pos + 1;
				while( i < subEnd && levels(i) == level )
					i++;

				shapeRange( text, pos, i, 0, attr, metrics, level, script );
				pos = i;
			}
		};

		// Shapes a part of the text with the same font and size, splitting it at control characters.

		auto shapePart = [&]( int begin, int end, const TextAttr& attr )
		{
			if( end <= begin )
				return;

			FontMetrics metrics = attr.pFont->metrics(attr.size);

			int partBegin = begin;
			for( int i = begin ; i < end ; i++ )
			{
				if( uint8_t(text[i]) < 0x20 )
				{
					shapeText( partBegin, i, attr, metrics );

					if( text[i] == '\t' )
					{
						int glyph = int(shaping.glyphs.size());
						addSegment( i, i+1, glyph, glyph, nullptr, attr, metrics, paragraphLevel(i) )->bTab = true;
					}
					partBegin = i + 1;
				}
			}
			shapeText( partBegin, end, attr, metrics );
		};

		// Go through the runs of the markup and the gaps between them, joining neighbours
		// with the same font and size.

		const auto& runs = pData->markup.runs;
		int nbRuns = int(runs.size());

		int			partBegin = regionBegin;
		int			partEnd = regionBegin;
		TextAttr	partAttr;

		int pos = regionBegin;
		int runIdx = int( std::upper_bound( runs.begin(), runs.end(), regionBegin, [](int ofs, const Run& run) { return ofs < run.end; } ) - runs.begin() );

		while( pos < regionEnd )
		{
			const Run * pRun = (runIdx < nbRuns && runs[runIdx].begin <= pos) ? &runs[runIdx] : nullptr;
			int spanEnd = pRun ? std::min(pRun->end, regionEnd) : (runIdx < nbRuns ? std::min(runs[runIdx].begin, regionEnd) : regionEnd);

			if( pRun )
				runIdx++;

			if( spanEnd <= pos )
				continue;

			if( pRun && pRun->bHidden )
			{
				shapePart( partBegin, partEnd, partAttr );
				partBegin = partEnd = spanEnd;
				pos = spanEnd;
				continue;
			}

			TextAttr attr = baseAttr;
			if( pRun )
			{
				for( int i = 0 ; i < pRun->nbStyles ; i++ )
					pRun->styles[i]->addToAttr( state, &attr, scale );
			}

			if( pRun && pRun->substitute )
			{
				shapePart( partBegin, partEnd, partAttr );
				partBegin = partEnd = spanEnd;

				// The run is displayed as its substitute, shaped on its own.

				std::string substitute = Utf8::fromCodepoint(pRun->substitute);

				int first = int(shaping.glyphs.size());
				shapeRange( substitute, 0, int(substitute.size()), pRun->begin, attr, attr.pFont->metrics(attr.size), levels(pRun->begin), 0 );

				for( int i = first ; i < int(shaping.glyphs.size()) ; i++ )
					shaping.glyphs[i].cluster = pRun->begin;

				for( int i = int(shaping.segments.size()) - 1 ; i >= 0 && shaping.segments[i].firstGlyph >= first ; i-- )
				{
					shaping.segments[i].begin = pRun->begin;
					shaping.segments[i].end = spanEnd;
					shaping.segments[i].bSubstitute = true;
				}

				pos = spanEnd;
				continue;
			}

			if( partEnd > partBegin && (partEnd != pos || !_sameShaping(attr, partAttr)) )
			{
				shapePart( partBegin, partEnd, partAttr );
				partBegin = pos;
			}
			else if( partEnd == partBegin )
				partBegin = pos;

			partEnd = spanEnd;
			partAttr = attr;
			pos = spanEnd;
		}

		shapePart( partBegin, partEnd, partAttr );
	}

	//____ charAtPos() _________________________________________________________

	int FlowTextLayout::charAtPos( const TextItem * pText, CoordSPX pos ) const
	{
		int line = _lineAtPosY(pText, pos.y, SelectMode::Marked );
		if( line == -1 )
			return -1;

		return  _charAtPosX(pText, line, pos.x, SelectMode::Marked );
	}

	//_____ charPos() ______________________________________________________

	CoordSPX FlowTextLayout::charPos( const TextItem * pText, int charOfs ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return CoordSPX();

		const TextData * pData = _data(pText);

		spx caretX, cellX, cellWidth;
		bool bRightToLeft;
		_locate( pText, line, charOfs, CaretSide::Auto, caretX, cellX, cellWidth, bRightToLeft );

		spx ofsY = _linePosY(pData, line, _size(pText).h ) + pData->lines[line].base;
		return CoordSPX(caretX,ofsY);
	}

	//____ charRect() ________________________________________________________

	RectSPX FlowTextLayout::charRect( const TextItem * pText, int charOfs ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return RectSPX();

		const TextData * pData = _data(pText);

		spx caretX, cellX, cellWidth;
		bool bRightToLeft;
		_locate( pText, line, charOfs, CaretSide::Auto, caretX, cellX, cellWidth, bRightToLeft );

		return RectSPX( cellX, _linePosY( pData, line, _size(pText).h ), cellWidth, pData->lines[line].height );
	}

	//____ charLine() ________________________________________________________

	int FlowTextLayout::charLine( const TextItem * pText, int charOfs ) const
	{
		if( charOfs < 0 )
			return -1;

		const auto& lines = _data(pText)->lines;

		auto it = std::upper_bound( lines.begin(), lines.end(), charOfs, [](int ofs, const LineInfo& line) { return ofs < line.end; } );
		if( it == lines.end() )
			return -1;

		return int(it - lines.begin());
	}

	//____ lineBegin() ________________________________________________________

	int FlowTextLayout::lineBegin( const TextItem * pText, int lineNb ) const
	{
		const auto& lines = _data(pText)->lines;

		if( lineNb < 0 || lineNb >= int(lines.size()) )
			return -1;

		return lines[lineNb].begin;
	}

	//____ lineEnd() ___________________________________________________________

	int FlowTextLayout::lineEnd( const TextItem * pText, int lineNb ) const
	{
		const auto& lines = _data(pText)->lines;

		if( lineNb < 0 || lineNb >= int(lines.size()) )
			return -1;

		return lines[lineNb].end;
	}

	//____ wordBegin() _________________________________________________________

	// Words are found by the rules of Unicode: a word of letters and numbers, a run of
	// whitespace or punctuation.

	int FlowTextLayout::wordBegin( const TextItem * pText, int charOfs ) const
	{
		const auto& flags = _data(pText)->shaping.charFlags;
		int len = int(flags.size());

		if( len == 0 )
			return 0;

		charOfs = std::min( std::max(charOfs, 0), len - 1 );
		while( charOfs > 0 && !(flags[charOfs] & c_wordStart) )
			charOfs--;

		return charOfs;
	}

	//____ wordEnd() ___________________________________________________________

	int FlowTextLayout::wordEnd( const TextItem * pText, int charOfs ) const
	{
		const auto& flags = _data(pText)->shaping.charFlags;
		int len = int(flags.size());

		if( charOfs >= len )
			return len;

		charOfs = std::max(charOfs, 0) + 1;
		while( charOfs < len && !(flags[charOfs] & c_wordStart) )
			charOfs++;

		return charOfs;
	}

	//____ _cellSpan() _________________________________________________________

	// Left and right edge of a cell of a cluster of the given width, from its left end.
	// Cells of right-to-left clusters go from right to left.

	static void _cellSpan( spx width, int nbCells, int cell, bool bRightToLeft, spx& left, spx& right )
	{
		spx cellWidth = width / nbCells;

		if( !bRightToLeft )
		{
			left = cellWidth * cell;
			right = cell == nbCells - 1 ? width : left + cellWidth;
		}
		else
		{
			right = width - cellWidth * cell;
			left = cell == nbCells - 1 ? 0 : right - cellWidth;
		}
	}

	//____ _locate() _____________________________________________________________
	/*
		Finds where the caret goes for charOfs on a line, and the cell of its character.
		With a side of Before or After (see CaretSide) the caret goes with the character
		before or after, if there is one on the line. bRightToLeft is the direction of the
		character the caret goes with. With Auto it goes like this:

		Between characters of the same direction the caret is between their cells. Where
		the direction changes the two cells can be far apart on screen, and the caret goes
		with the character of the higher bidi level, the one more deeply embedded: at the
		leading edge of the character at charOfs (its left edge in left-to-right text, its
		right edge in right-to-left text), or at the trailing edge of the character before
		it. So the caret stays right after what was just typed, as when typing Latin
		letters into Arabic text, and each offset of a line has a place of its own.

		Without a character at charOfs on the line, as at its end, the caret is at the
		trailing edge of the character before. Returns false if the character isn't on the
		line, with a cell width of 0.
	*/

	bool FlowTextLayout::_locate( const TextItem * pText, int line, int charOfs, CaretSide side, spx& caretX, spx& cellX, spx& cellWidth, bool& bRightToLeft ) const
	{
		const LineInfo * pLine = &_data(pText)->lines[line];

		ClusterBuffer clusters;
		spx visualWidth = _visualClusters( pText, pLine, clusters );
		spx lineX = _visualLineX( pLine, _size(pText).w, visualWidth );

		return _locateIn( pText, pLine, clusters, lineX, charOfs, side, caretX, cellX, cellWidth, bRightToLeft );
	}

	bool FlowTextLayout::_locateIn( const TextItem * pText, const LineInfo * pLine, const ClusterBuffer& clusters, spx lineX,
									int charOfs, CaretSide side, spx& caretX, spx& cellX, spx& cellWidth, bool& bRightToLeft ) const
	{
		const TextData * pData = _data(pText);

		// Find the cell of the character at charOfs and of the character before it on the line.

		struct Cell
		{
			const VisualCluster *	pCluster = nullptr;
			int						begin = -1;
			spx						left = 0;		// From the left of the line.
			spx						right = 0;
		};

		Cell	cur, prev;
		const VisualCluster * pFirst = nullptr;

		for( auto& c : clusters )
		{
			if( !pFirst || c.begin < pFirst->begin )
				pFirst = &c;

			if( c.begin > charOfs )
				continue;

			int cells[c_maxClusterCells];
			int nbCells = (c.pSegment->bSubstitute || c.pSegment->bTab) ? (cells[0] = c.begin, 1) : _clusterCells( pData->shaping, c.begin, c.end, cells, c_maxClusterCells );

			for( int i = 0 ; i < nbCells ; i++ )
			{
				int next = i + 1 < nbCells ? cells[i+1] : c.end;
				Cell * pCell = nullptr;

				if( cells[i] <= charOfs && charOfs < next )
					pCell = &cur;
				else if( cells[i] < charOfs && cells[i] > prev.begin )
					pCell = &prev;

				if( pCell )
				{
					spx left, right;
					_cellSpan( c.width, nbCells, i, c.bRightToLeft, left, right );
					pCell->pCluster = &c;
					pCell->begin = cells[i];
					pCell->left = lineX + c.x + left;
					pCell->right = lineX + c.x + right;
				}
			}
		}

		if( cur.pCluster )
		{
			cellX = cur.left;
			cellWidth = cur.right - cur.left;

			bool bWithPrev = side == CaretSide::Before || (side == CaretSide::Auto && prev.pCluster && prev.pCluster->level > cur.pCluster->level);

			if( prev.pCluster && bWithPrev )
			{
				bRightToLeft = prev.pCluster->bRightToLeft;
				caretX = bRightToLeft ? prev.left : prev.right;
			}
			else
			{
				bRightToLeft = cur.pCluster->bRightToLeft;
				caretX = bRightToLeft ? cur.right : cur.left;
			}
			return true;
		}

		cellWidth = 0;

		if( prev.pCluster )
		{
			bRightToLeft = prev.pCluster->bRightToLeft;
			caretX = bRightToLeft ? prev.left : prev.right;
		}
		else if( pFirst )
		{
			bRightToLeft = pFirst->bRightToLeft;
			caretX = lineX + pFirst->x + (bRightToLeft ? pFirst->width : 0);
		}
		else
		{
			bRightToLeft = (pLine->level & 1) != 0;
			caretX = _linePosX( pLine, _size(pText).w ) + (bRightToLeft ? pLine->width : 0);
		}

		cellX = caretX;
		return false;
	}

	//____ _caretRect() __________________________________________________________

	// Rectangle for the caret at charOfs: from where it goes, as wide as the character. An
	// overwrite caret gets the cell of the character it overwrites, which in right-to-left
	// text is left of where the caret goes, and can be elsewhere where the direction changes.

	RectSPX FlowTextLayout::_caretRect( const TextItem * pText, int charOfs ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return RectSPX();

		const TextData * pData = _data(pText);

		CaretSide side = charOfs == _caretOfs(pText) ? _caretSide(pText) : CaretSide::Auto;

		spx caretX, cellX, cellWidth;
		bool bRightToLeft;
		_locate( pText, line, charOfs, side, caretX, cellX, cellWidth, bRightToLeft );

		Caret * pCaret = _caret();
		bool bOverwrite = pCaret && pCaret->mode() == CaretMode::Overwrite;

		return RectSPX( bOverwrite ? cellX : caretX, _linePosY( pData, line, _size(pText).h ), cellWidth, pData->lines[line].height );
	}

	//____ _lastCaretPos() _______________________________________________________

	int FlowTextLayout::_lastCaretPos( const TextData * pData, const LineInfo * pLine ) const
	{
		return _skipHidden( pData, _prevGrapheme( pData, pLine->end ), false );
	}

	//____ _caretStep() __________________________________________________________
	/*
		Moves the caret one step left or right on screen, which in right-to-left text is
		forward or backward in the text the other way around. Past the end of a line it
		goes to the next line in the order of the text, or the one before.

		The caret goes through the places on the line where it can be, each once, left to
		right or right to left. Where the direction changes, one place can be at the end of
		one character and the start of another, even of characters far apart in the text.
		There the caret goes with the character on the side it comes from: moving right,
		the one to its left. side is that of the caret at charOfs and is set to that of the
		caret returned.

		Without bSides the caret has no side but goes where _locate() puts it with Auto,
		which places it at each place on the line once as well, for callers that don't
		keep the side.
	*/

	int FlowTextLayout::_caretStep( const TextItem * pText, int charOfs, CaretSide& side, bool bRight, bool bSides ) const
	{
		const TextData * pData = _data(pText);

		int line = charLine( pText, charOfs );
		if( line < 0 )
			return charOfs;

		const LineInfo * pLine = &pData->lines[line];
		int lastCaretPos = _lastCaretPos( pData, pLine );

		ClusterBuffer clusters;
		spx visualWidth = _visualClusters( pText, pLine, clusters );
		spx lineX = _visualLineX( pLine, _size(pText).w, visualWidth );

		if( !clusters.empty() )
		{
			int firstOfs = clusters.front().begin;
			for( auto& c : clusters )
				firstOfs = std::min( firstOfs, c.begin );

			// All places of the caret on the line: each offset going with the character before
			// it and with the one after, and whether that character is left of the place.

			struct Stop
			{
				spx			x;
				int			ofs;
				CaretSide	side;
				bool		bCharLeft;
			};

			LocalVector<Stop,256> stops;

			auto addStops = [&]( int ofs )
			{
				if( !bSides )
				{
					spx x, cellX, cellWidth;
					bool bRtl;
					_locateIn( pText, pLine, clusters, lineX, ofs, CaretSide::Auto, x, cellX, cellWidth, bRtl );
					stops.push_back( { x, ofs, CaretSide::Auto, false } );
					return;
				}

				for( CaretSide s : { CaretSide::Before, CaretSide::After } )
				{
					spx x, cellX, cellWidth;
					bool bRtl;
					bool bCur = _locateIn( pText, pLine, clusters, lineX, ofs, s, x, cellX, cellWidth, bRtl );

					// The caret is at the start of the character after it, or at the end of the one before.

					bool bWithCur = bCur && (s == CaretSide::After || ofs <= firstOfs);
					stops.push_back( { x, ofs, s, bWithCur ? bRtl : !bRtl } );
				}
			};

			bool bHasLast = false;
			for( auto& c : clusters )
			{
				int cells[c_maxClusterCells];
				int nbCells = (c.pSegment->bSubstitute || c.pSegment->bTab) ? (cells[0] = c.begin, 1) : _clusterCells( pData->shaping, c.begin, c.end, cells, c_maxClusterCells );

				for( int cell = 0 ; cell < nbCells ; cell++ )
				{
					if( cells[cell] <= lastCaretPos )
						addStops( cells[cell] );
					if( cells[cell] == lastCaretPos )
						bHasLast = true;
				}
			}

			if( !bHasLast )
				addStops( lastCaretPos );

			// Where we are.

			spx caretX, cellX, cellWidth;
			bool bRightToLeft;
			_locateIn( pText, pLine, clusters, lineX, charOfs, bSides ? side : CaretSide::Auto, caretX, cellX, cellWidth, bRightToLeft );

			// The closest place in our direction, going with the character on the side we come from
			// if there are more there.

			const Stop * pNext = nullptr;
			for( auto& stop : stops )
			{
				if( bRight ? stop.x <= caretX : stop.x >= caretX )
					continue;

				if( pNext )
				{
					if( stop.x != pNext->x )
					{
						if( bRight ? stop.x > pNext->x : stop.x < pNext->x )
							continue;
					}
					else if( !bSides || pNext->bCharLeft == bRight || stop.bCharLeft != bRight )
						continue;
				}
				pNext = &stop;
			}

			if( pNext )
			{
				if( bSides )
					side = pNext->side;
				int ofs = pNext->ofs;
				if( ofs == charOfs )
					return ofs;
				return ofs > charOfs ? _skipHiddenForward( pData, ofs ) : _skipHiddenBackward( pData, ofs );
			}
		}

		// Off the end of the line.

		bool bForward = bRight != ((pLine->level & 1) != 0);
		int nbLines = int(pData->lines.size());

		if( bForward )
		{
			if( line + 1 >= nbLines )
				return charOfs;
			if( bSides )
				side = CaretSide::After;
			return _skipHiddenForward( pData, pData->lines[line+1].begin );
		}
		else
		{
			if( line == 0 )
				return charOfs;
			if( bSides )
				side = CaretSide::Before;
			return _lastCaretPos( pData, &pData->lines[line-1] );
		}
	}

	//____ _rangeRects() _________________________________________________________

	// Rectangles covering the characters from begin to end, one or more per line.

	void FlowTextLayout::_rangeRects( const TextItem * pText, int begin, int end, RectBuffer& rects ) const
	{
		rects.clear();

		const TextData * pData = _data(pText);

		int begLine = charLine( pText, begin );
		int endLine = charLine( pText, end );
		if( begLine < 0 || endLine < 0 )
			return;

		SizeSPX canvas = _size(pText);
		ClusterBuffer clusters;

		spx lineY = _linePosY( pData, begLine, canvas.h );

		for( int line = begLine ; line <= endLine ; line++ )
		{
			const LineInfo * pLine = &pData->lines[line];

			spx visualWidth = _visualClusters( pText, pLine, clusters );
			spx lineX = _visualLineX( pLine, canvas.w, visualWidth );

			size_t firstOnLine = rects.size();

			for( auto& c : clusters )
			{
				if( c.end <= begin || c.begin >= end )
					continue;

				int cells[c_maxClusterCells];
				int nbCells = (c.pSegment->bSubstitute || c.pSegment->bTab) ? (cells[0] = c.begin, 1) : _clusterCells( pData->shaping, c.begin, c.end, cells, c_maxClusterCells );

				for( int k = 0 ; k < nbCells ; k++ )
				{
					int cell = c.bRightToLeft ? nbCells - 1 - k : k;
					if( cells[cell] < begin || cells[cell] >= end )
						continue;

					spx left, right;
					_cellSpan( c.width, nbCells, cell, c.bRightToLeft, left, right );

					spx x1 = lineX + c.x + left;
					spx x2 = lineX + c.x + right;

					if( rects.size() > firstOnLine && rects.back().x + rects.back().w == x1 )
						rects.back().w += x2 - x1;
					else
						rects.push_back( RectSPX( x1, lineY, x2 - x1, pLine->height ) );
				}
			}

			lineY += pLine->spacing;
		}
	}

	//____ _update() ___________________________________________________________

	void FlowTextLayout::_update(int microPassed, int64_t microsecTimestamp)
	{
		if( m_pFocusedText && _caretVisible(m_pFocusedText) )
		{
			Caret * pCaret = _caret();
			if( pCaret )
			{
				int ms = microPassed / 1000;

				bool bDirty = pCaret->tick( ms );
				if( bDirty )
				{
					int caretOfs = _caretOfs(m_pFocusedText);
					_setTextDirty( m_pFocusedText, pCaret->dirtyRect(_caretRect(m_pFocusedText, caretOfs), _scale(m_pFocusedText)) );
				}
			}
		}
	}

	//____ render()___________________________________________________________

	void FlowTextLayout::render( TextItem * pText, GfxDevice * pDevice, const RectSPX& canvas )
	{
		int		scale = _scale(pText);
		State	state = _state(pText);
		int		textLen = _length(pText);

		TextData * pData = _data(pText);

		CoordSPX lineStart = canvas.pos();
		lineStart.y += _textPosY( pData, canvas.h );

		TextAttr		baseAttr;
		_baseStyle(pText)->exportAttr( state, &baseAttr, scale );

		Color	baseTint = pDevice->tintColor();
		Color	localTint = Color::White;

		BlendMode renderMode = pDevice->blendMode();

		// Limit our cliplist if needed

		bool bOverflow = pData->textSize.w > canvas.w || pData->textSize.h > canvas.h;

		ClipPopData popData;
		if( bOverflow )
			popData = limitClipList(pDevice, canvas);

		// Prepare ellipsis

		Font *		pEllipsisFont = nullptr;
		GlyphId		ellipsisGlyph = 0;
		spx			ellipsisAdvance = 0;
		int			nbEllipsisGlyphs = 0;
		spx			ellipsisLength = 0;
		bool 		bNeedsEllipsis = false;

		if( m_bAutoEllipsis && bOverflow && !_caretVisible(pText) )
		{
			bNeedsEllipsis = true;

			Font * pFont = baseAttr.pFont.rawPtr();

			if( (ellipsisGlyph = pFont->glyphId(c_ellipsisCode)) != 0 || (ellipsisGlyph = pFont->glyphId(c_legacyEllipsisCode)) != 0 )
			{
				pEllipsisFont = pFont;
				nbEllipsisGlyphs = 1;
			}
			else
			{
				pEllipsisFont = pFont->fontFor('.', ellipsisGlyph);
				nbEllipsisGlyphs = 3;
			}

			if( pEllipsisFont )
				ellipsisAdvance = pEllipsisFont->advance(ellipsisGlyph, baseAttr.size);
			ellipsisLength = ellipsisAdvance * nbEllipsisGlyphs;
		}

		// Render back colors

		_renderBack( pText, pDevice, canvas );

		// Render selection background

		int selBeg, selEnd;
		std::tie(selBeg,selEnd) = _selection(pText);

		if( selBeg != selEnd && m_selectionBackBlend != BlendMode::Ignore )
		{
			if( m_selectionBackBlend != BlendMode::Undefined )
				pDevice->setBlendMode( m_selectionBackBlend );
			_renderBackSection( pText, pDevice, canvas, selBeg, selEnd, m_selectionBackColor );
			pDevice->setBlendMode( renderMode );
		}

		// Render the lines

		const RectSPX& clip = pDevice->clipBounds();

		Cursor			cursor( this, pText, pData, scale, state );
		bool			bInSelection = false;
		bool			bColorTint = false;				// Tint is set for glyphs with colors of their own.

		auto setTextTint = [&]()
		{
			if (bInSelection)
				pDevice->setTintColor(baseTint * Color::blend(localTint, m_selectionCharColor, m_selectionCharBlend));
			else
				pDevice->setTintColor( baseTint * localTint );
			bColorTint = false;
		};

		ClusterBuffer	clusters;
		bool			bRecalcColor = true;

		const std::string&	text = _text(pText);
		const ShapedGlyph *	glyphs = pData->shaping.glyphs.data();

		struct DecorationLine				// Underline or strikethrough.
		{
			spx		begin;
			spx		end;
			spx		y;
			spx		thickness;
			Color	color;
		};

		LocalVector<DecorationLine,16> decorationLines;

		int nbLines = int(pData->lines.size());
		for( int i = 0 ; i < nbLines ; i++ )
		{
			const LineInfo * pLine = &pData->lines[i];

			if( lineStart.y < clip.y + clip.h && lineStart.y + pLine->height > clip.y )
			{
				bool bLineHasEllipsis = false;
				bool bFitEllipsis = false;
				if( bNeedsEllipsis )
				{
					if( pLine->width > canvas.w )
						bLineHasEllipsis = true;
					else if( m_bLineWrap )
					{
						if( i+1 < nbLines && lineStart.y + pLine->spacing + pLine[1].height > clip.y + clip.h )
						{
							bLineHasEllipsis = true;
							bFitEllipsis = true;
						}
						else if( lineStart.y + pLine->spacing + pLine->height > clip.y + clip.h )
						{
							// Prevent partially displayed line from being displayed.
							// We might get here if previous line with ellipsis is skipped due to clipping.

							break;
						}
					}
				}

				// A line with an ellipsis isn't justified, as it ends at the ellipsis.

				spx visualWidth = _visualClusters( pText, pLine, clusters, !bLineHasEllipsis );
				spx rightToLeftAdjust = (pLine->level & 1) ? pLine->width - visualWidth : 0;

				lineStart.x = canvas.x + _visualLineX( pLine, canvas.w, visualWidth );

				if( bFitEllipsis )
				{
					// With lineWrap we readjust text for line that gets ellipsis since that might make it all fit.
					// The ellipsis goes where the line ends, left of right-to-left lines.

					if( pLine->level & 1 )
						lineStart.x = std::min( canvas.x + canvas.w - visualWidth, canvas.x + ellipsisLength + _linePosX( pLine, canvas.w - ellipsisLength ) + rightToLeftAdjust );
					else
						lineStart.x = std::max( canvas.x, canvas.x + _linePosX( pLine, canvas.w - ellipsisLength ) + rightToLeftAdjust );
				}

				spx		baseline = lineStart.y + pLine->base;
				spx		ellipsisX = 0;

				// A right-to-left line keeps what fits from its right, where it begins, and gets
				// the ellipsis left of that. Clusters are drawn left to right, from firstKept.

				int		firstKept = 0;

				if( bLineHasEllipsis && (pLine->level & 1) )
				{
					firstKept = int(clusters.size());
					ellipsisX = std::min( visualWidth, canvas.x + canvas.w - lineStart.x ) - ellipsisLength;

					for( int k = int(clusters.size()) - 1 ; k >= 0 ; k-- )
					{
						const VisualCluster& c = clusters[k];
						const Segment& seg = * c.pSegment;

						bool bWhitespace = seg.bTab || (!seg.bSubstitute && _isWhitespace(Utf8::codepointAt(text, c.begin)));
						if( bWhitespace || c.width <= 0 )
							continue;

						if( lineStart.x + c.x - ellipsisLength < canvas.x )
							break;

						firstKept = k;
						ellipsisX = c.x - ellipsisLength;
					}
				}

				decorationLines.clear();
				int lastDecorationLine[2] = { -1, -1 };		// Last underline and strikethrough segment, for merging.

				for( int k = firstKept ; k < int(clusters.size()) ; k++ )
				{
					const VisualCluster& c = clusters[k];
					int charOfs = c.begin;

					if( cursor.seek(charOfs) )
					{
						localTint = cursor.attr().color;
						bRecalcColor = true;
					}

					bool bSelected = charOfs >= selBeg && charOfs < selEnd;
					if( bSelected != bInSelection )
					{
						bInSelection = bSelected;
						bRecalcColor = true;
					}

					if( bRecalcColor )
					{
						setTextTint();
						bRecalcColor = false;
					}

					const Segment& seg = * c.pSegment;

					spx lineX = c.x;
					spx advance = c.width;
					spx x = lineX + advance;

					bool bWhitespace = seg.bTab || (!seg.bSubstitute && _isWhitespace(Utf8::codepointAt(text, charOfs)));

					if( !bWhitespace && advance > 0 && !(pLine->level & 1) )
					{
						if( bLineHasEllipsis && lineX + advance + ellipsisLength > canvas.w - (lineStart.x - canvas.x) )
							break;

						ellipsisX = x;
					}

					// Glyphs of right-to-left text are stored in the order of the text, so drawn last first.
					// Spaces are shaped, as their neighbours may depend on them, but have nothing to draw.

					bool bSpace = seg.bTab || (!seg.bSubstitute && Unicode::isSpace(Utf8::codepointAt(text, charOfs)));

					spx glyphX = lineStart.x + lineX;
					for( int n = 0 ; !bSpace && n < c.endGlyph - c.firstGlyph ; n++ )
					{
						const ShapedGlyph& glyph = glyphs[ c.bRightToLeft ? c.endGlyph - 1 - n : c.firstGlyph + n ];

						GlyphBitmap bitmap;
						if( seg.pFont->glyphBitmap(glyph.id, seg.size, bitmap) )
						{
							// Glyphs with colors of their own, like emoji, only take the alpha of the text.

							if( bitmap.bColor != bColorTint )
							{
								bColorTint = bitmap.bColor;
								if( bColorTint )
								{
									Color tint = Color::White;
									tint.a = localTint.a;
									pDevice->setTintColor( baseTint * tint );
								}
								else
									setTextTint();
							}

							pDevice->setBlitSource(bitmap.pSurface);
							pDevice->blit( CoordSPX(glyphX + glyph.offsetX + bitmap.bearingX, baseline + glyph.offsetY + bitmap.bearingY), bitmap.rect );
						}
						glyphX += glyph.advance;
					}

					TextDecoration decoration = cursor.attr().decoration;

					if( decoration != TextDecoration::None && decoration != TextDecoration::Undefined && x > lineX )
					{
						// Placed and as thick as the font of the style says, so fallback fonts of
						// the text don't break the line.

						const FontMetrics& metrics = cursor.metrics();

						Color color = bInSelection ? Color::blend(localTint, m_selectionCharColor, m_selectionCharBlend) : localTint;

						const TextDecoration kinds[2] = { TextDecoration::Underline, TextDecoration::Strikethrough };

						for( int k = 0 ; k < 2 ; k++ )
						{
							if( (decoration & kinds[k]) == TextDecoration::None )
								continue;

							spx y, thickness;
							if( kinds[k] == TextDecoration::Underline )
							{
								y = baseline + metrics.underlinePos;
								thickness = metrics.underlineThickness;
							}
							else
							{
								y = baseline + metrics.strikethroughPos;
								thickness = metrics.strikethroughThickness;
							}

							int last = lastDecorationLine[k];
							if( last >= 0 && decorationLines[last].end == lineX && decorationLines[last].color == color
								&& decorationLines[last].y == y && decorationLines[last].thickness == thickness )
								decorationLines[last].end = x;
							else
							{
								lastDecorationLine[k] = int(decorationLines.size());
								decorationLines.push_back( { lineX, x, y, thickness, color } );
							}
						}
					}

				}

				// Draw underlines and strikethroughs

				if( !decorationLines.empty() )
				{
					pDevice->setTintColor( baseTint );
					for( auto& d : decorationLines )
						pDevice->fill( RectSPX( lineStart.x + d.begin, d.y, d.end - d.begin, d.thickness ), d.color );
					bRecalcColor = true;
				}

				if( bLineHasEllipsis )
				{
					pDevice->setTintColor( baseTint * baseAttr.color );
					bRecalcColor = true;

					GlyphBitmap bitmap;
					if( pEllipsisFont && pEllipsisFont->glyphBitmap(ellipsisGlyph, baseAttr.size, bitmap) )
					{
						pDevice->setBlitSource(bitmap.pSurface);

						spx x = lineStart.x + ellipsisX;
						for( int n = 0 ; n < nbEllipsisGlyphs ; n++ )
						{
							pDevice->blit( CoordSPX(x + bitmap.bearingX, baseline + bitmap.bearingY), bitmap.rect );
							x += ellipsisAdvance;
						}
					}

					// In linewrap mode we need to prevent us from drawing an extra half-hidden line below our ellipsis

					if( m_bLineWrap )
						break;
				}
			}

			lineStart.y += pLine->spacing;
		}

		pDevice->setTintColor( baseTint );

		// Underline text being composed in an input method.

		int compositionBegin, compositionEnd;
		std::tie(compositionBegin, compositionEnd) = _composition(pText);
		if( compositionEnd > compositionBegin )
		{
			RectBuffer rects;
			_rangeRects( pText, compositionBegin, compositionEnd, rects );

			spx thickness = baseAttr.pFont->metrics(baseAttr.size).underlineThickness;
			for( auto& r : rects )
				pDevice->fill( RectSPX( canvas.x + r.x, canvas.y + r.y + r.h - thickness, r.w, thickness ), baseAttr.color );
		}

		// Render caret (if there is any)

		if( _caretVisible(pText) )
		{
			Caret * pCaret = _caret();
			if( pCaret )
				pCaret->render( pDevice, _caretRect(pText, _caretOfs(pText)) + canvas.pos(), scale );
		}

		// Pop any changes to cliplist.

		popClipList(pDevice, popData);
	}

	//____ _renderBack()___________________________________________________________

	void FlowTextLayout::_renderBack( TextItem * pText, GfxDevice * pDevice, const RectSPX& canvas )
	{
		const TextData * pData = _data(pText);
		State state = _state(pText);
		int textLen = _length(pText);

		Color baseColor = _baseStyle(pText)->backColor(state);
		if( baseColor == Color::Undefined )
			baseColor = Color::Transparent;

		if( pData->markup.runs.empty() )
		{
			if( baseColor.a != 0 )
				_renderBackSection( pText, pDevice, canvas, 0, textLen, baseColor );
			return;
		}

		// Render sections of text with different background colors, merging neighbours with same color.

		Color	sectionColor = baseColor;
		int		sectionBegin = 0;

		auto addSection = [&](int begin, Color color)
		{
			if( color == sectionColor )
				return;

			if( sectionColor.a != 0 && begin > sectionBegin )
				_renderBackSection( pText, pDevice, canvas, sectionBegin, begin, sectionColor );

			sectionColor = color;
			sectionBegin = begin;
		};

		for( auto& run : pData->markup.runs )
		{
			Color color = baseColor;
			for( int i = 0 ; i < run.nbStyles ; i++ )
			{
				Color c = run.styles[i]->backColor(state);
				if( c != Color::Undefined )
					color = c;
			}

			addSection( run.begin, color );
			addSection( run.end, baseColor );
		}

		if( sectionColor.a != 0 && textLen > sectionBegin )
			_renderBackSection( pText, pDevice, canvas, sectionBegin, textLen, sectionColor );
	}

	//____ _renderBackSection() ________________________________________________

	void FlowTextLayout::_renderBackSection( TextItem * pText, GfxDevice * pDevice, const RectSPX& canvas,
											int begChar, int endChar, Color color )
	{
		RectBuffer rects;
		_rangeRects( pText, begChar, endChar, rects );

		for( auto& r : rects )
			pDevice->fill( r + canvas.pos(), color );
	}

	//____ caretMove() ________________________________________________________

	void FlowTextLayout::caretMove( TextItem * pText, int newOfs, int oldOfs )
	{
		Caret * pCaret = _caret();
		if( _caretVisible(pText) && pCaret )
		{
			bool bDirty = pCaret->restartCycle();

			if( bDirty || oldOfs != newOfs )
			{
				_setTextDirty( pText, pCaret->dirtyRect( _caretRect(pText, newOfs), _scale(pText) ));

				if( oldOfs != newOfs )
					_setTextDirty( pText, pCaret->dirtyRect( _caretRect(pText, oldOfs), _scale(pText)) );
			}
		}
	}

	//____ selectionChange() __________________________________________________

	void FlowTextLayout::selectionChange( TextItem * pText, int selectOfs, int caretOfs, int oldSelectOfs, int oldCaretOfs )
	{
		int oldBeg = std::min(oldSelectOfs,oldCaretOfs);
		int oldEnd = std::max(oldSelectOfs,oldCaretOfs);

		int newBeg = std::min(selectOfs,caretOfs);
		int newEnd = std::max(selectOfs,caretOfs);

		// Two cases here, either new and old selection overlaps or they are completely disjointed

		if( (newBeg < oldBeg && newEnd > oldBeg) || (newBeg >= oldBeg && oldEnd > newBeg) )
		{
			//  Selection is overlapping, we just need to modify it at the edges

			if( oldBeg != newBeg )
			{
				int beg = std::min(oldBeg,newBeg);
				int len = std::max(oldBeg,newBeg) - beg;

				_setTextDirty( pText, rectForRange( pText, beg, len ) );
			}

			if( oldEnd != newEnd )
			{
				int beg = std::min(oldEnd,newEnd);
				int len = std::max(oldEnd,newEnd) - beg;

				_setTextDirty( pText, rectForRange( pText, beg, len ) );
			}
		}
		else
		{
			// Selection is not overlapping, we have two dirty areas

			if( oldEnd != oldBeg )
				_setTextDirty( pText, rectForRange( pText, oldBeg, oldEnd - oldBeg ));
			if( newEnd != newBeg )
				_setTextDirty( pText, rectForRange( pText, newBeg, newEnd - newBeg ));
		}

		// Update/redraw the caret

		caretMove( pText, caretOfs, oldCaretOfs );
	}

	//____ onTextModified() ____________________________________________________

	void FlowTextLayout::onTextModified( TextItem * pText, int ofs, int charsRemoved, int charsAdded )
	{
		TextData * pData = _data(pText);

		Markup oldMarkup;
		std::swap( oldMarkup, pData->markup );
		_parse( _text(pText), pData->markup );

		// Shape and lay out again only the paragraphs the edit touched if we can.

		int regionBegin, regionEnd, oldRegionEnd;
		if( !_reshapeEdit( pText, pData, oldMarkup, ofs, charsRemoved, charsAdded, regionBegin, regionEnd, oldRegionEnd ) ||
			pData->scaleUsed != pData->shaping.scale )
		{
			_shape( pText, pData, _scale(pText), _state(pText), pData->shaping );
			_refresh(pText, false, false, true);
			return;
		}

		SizeSPX textSize, defaultSize;

		if( m_bLineWrap )
		{
			_relayoutRegion( pText, pData, _size(pText).w, regionBegin, regionEnd, oldRegionEnd, pData->lines );
			_relayoutRegion( pText, pData, -1, regionBegin, regionEnd, oldRegionEnd, pData->defaultLines );
			textSize = _linesSize( pData->lines );
			defaultSize = _linesSize( pData->defaultLines );
		}
		else
		{
			_relayoutRegion( pText, pData, -1, regionBegin, regionEnd, oldRegionEnd, pData->lines );
			textSize = defaultSize = _linesSize( pData->lines );
		}

		pData->matchingHeight = -1;

		if (defaultSize != pData->defaultSize || textSize != pData->textSize)
		{
			pData->textSize = textSize;
			pData->defaultSize = defaultSize;
			_requestTextResize(pText);
		}

		_setTextDirty(pText);
	}

	//____ _reshapeEdit() _______________________________________________________
	/*
		Shapes again only the paragraphs an edit touched, keeping the shaping of the others
		and moving that of those after it. Returns false, having changed nothing, if that
		can't be done: the shaping is for another scale or state, or the markup changed
		outside the paragraphs, as typing a '*' in Markdown can.
	*/

	bool FlowTextLayout::_reshapeEdit( const TextItem * pText, TextData * pData, const Markup& oldMarkup, int ofs, int nRemoved, int nAdded,
									   int& regionBegin, int& regionEnd, int& oldRegionEnd ) const
	{
		Shaping&			shaping = pData->shaping;
		const std::string&	text = _text(pText);
		int					len = int(text.size());
		int					delta = nAdded - nRemoved;

		if( shaping.scale != _scale(pText) || !(shaping.state == _state(pText)) || int(shaping.charFlags.size()) != len - delta )
			return false;

		if( ofs < 0 || nRemoved < 0 || nAdded < 0 || ofs + nAdded > len )
			return false;

		// The paragraphs of the edit, between newlines that aren't substituted.

		auto isParagraphEnd = [&]( int i )
		{
			if( text[i] != '\n' )
				return false;
			const Run * pRun = _runAt(pData, i);
			return !pRun || !pRun->substitute;
		};

		int begin = ofs;
		while( begin > 0 && !isParagraphEnd(begin - 1) )
			begin--;

		int end = ofs + nAdded;
		while( end < len && !isParagraphEnd(end) )
			end++;

		int oldEnd = end - delta;
		int oldLen = len - delta;

		// They must have been paragraphs before the edit too: Markdown can make a newline
		// substituted, or not, by what is typed before it.

		auto wasParagraphEnd = [&]( int oldOfs )
		{
			auto& runs = oldMarkup.runs;
			auto it = std::upper_bound( runs.begin(), runs.end(), oldOfs, [](int ofs, const Run& run) { return ofs < run.end; } );
			return !(it != runs.end() && it->begin <= oldOfs && it->substitute);
		};

		if( (begin > 0 && !wasParagraphEnd(begin - 1)) || (oldEnd < oldLen && !wasParagraphEnd(oldEnd)) )
			return false;

		// The markup outside them must be the same, moved after them, as far as shaping goes.

		auto sameRun = []( const Run& a, const Run& b, int shift )
		{
			if( a.begin != b.begin + shift || a.end != b.end + shift || a.nbStyles != b.nbStyles ||
				a.bHidden != b.bHidden || a.substitute != b.substitute )
				return false;
			for( int i = 0 ; i < a.nbStyles ; i++ )
				if( a.styles[i] != b.styles[i] )
					return false;
			return true;
		};

		const auto& newRuns = pData->markup.runs;
		const auto& oldRuns = oldMarkup.runs;

		size_t nb = 0;
		while( nb < newRuns.size() && newRuns[nb].end <= begin )
			nb++;
		size_t ob = 0;
		while( ob < oldRuns.size() && oldRuns[ob].end <= begin )
			ob++;
		if( nb != ob )
			return false;
		for( size_t i = 0 ; i < nb ; i++ )
			if( !sameRun(newRuns[i], oldRuns[i], 0) )
				return false;

		size_t na = newRuns.size();
		while( na > 0 && newRuns[na-1].begin > end )
			na--;
		size_t oa = oldRuns.size();
		while( oa > 0 && oldRuns[oa-1].begin > oldEnd )
			oa--;
		if( newRuns.size() - na != oldRuns.size() - oa )
			return false;
		for( size_t i = 0 ; i < newRuns.size() - na ; i++ )
			if( !sameRun(newRuns[na+i], oldRuns[oa+i], delta) )
				return false;

		// Shape the paragraphs and put them in place of the old ones.

		Shaping region;
		_shapeRegion( pText, pData, shaping.scale, shaping.state, begin, end, region );

		auto& segments = shaping.segments;
		auto& glyphs = shaping.glyphs;

		int s0 = int( std::lower_bound( segments.begin(), segments.end(), begin, [](const Segment& seg, int ofs) { return seg.begin < ofs; } ) - segments.begin() );
		int s1 = int( std::lower_bound( segments.begin(), segments.end(), oldEnd, [](const Segment& seg, int ofs) { return seg.begin < ofs; } ) - segments.begin() );

		int g0 = s0 < int(segments.size()) ? segments[s0].firstGlyph : int(glyphs.size());
		int g1 = s1 < int(segments.size()) ? segments[s1].firstGlyph : int(glyphs.size());
		int glyphDelta = int(region.glyphs.size()) - (g1 - g0);

		for( int i = g1 ; i < int(glyphs.size()) ; i++ )
			glyphs[i].cluster += delta;
		glyphs.erase( glyphs.begin() + g0, glyphs.begin() + g1 );
		glyphs.insert( glyphs.begin() + g0, region.glyphs.begin(), region.glyphs.end() );

		for( int i = s1 ; i < int(segments.size()) ; i++ )
		{
			Segment& seg = segments[i];
			seg.begin += delta;
			seg.end += delta;
			seg.firstGlyph += glyphDelta;
			seg.endGlyph += glyphDelta;
		}
		for( auto& seg : region.segments )
		{
			seg.firstGlyph += g0;
			seg.endGlyph += g0;
		}
		segments.erase( segments.begin() + s0, segments.begin() + s1 );
		segments.insert( segments.begin() + s0, region.segments.begin(), region.segments.end() );

		shaping.charFlags.erase( shaping.charFlags.begin() + begin, shaping.charFlags.begin() + oldEnd );
		shaping.charFlags.insert( shaping.charFlags.begin() + begin, region.charFlags.begin(), region.charFlags.end() );

		auto& paragraphs = shaping.paragraphs;
		int p0 = 0;
		while( p0 < int(paragraphs.size()) && paragraphs[p0].first < begin )
			p0++;
		int p1 = p0;
		while( p1 < int(paragraphs.size()) && paragraphs[p1].first <= oldEnd )
			p1++;
		for( int i = p1 ; i < int(paragraphs.size()) ; i++ )
			paragraphs[i].first += delta;
		paragraphs.erase( paragraphs.begin() + p0, paragraphs.begin() + p1 );
		paragraphs.insert( paragraphs.begin() + p0, region.paragraphs.begin(), region.paragraphs.end() );

		regionBegin = begin;
		regionEnd = end;
		oldRegionEnd = oldEnd;
		return true;
	}

	//____ onResized() ___________________________________________________________

	void FlowTextLayout::onResized( TextItem * pText, SizeSPX newSize, SizeSPX oldSize, int newScale, int oldScale )
	{
		if (m_bLineWrap || newScale != oldScale)
			_refresh(pText, false, newScale != oldScale, false);
	}

	//____ onStateChanged() ______________________________________________________

	void FlowTextLayout::onStateChanged( TextItem * pText, State newState, State oldState )
	{
		// TODO: Support for more than one input device, focusing different (or same) texts.

		if( newState.isFocused() != oldState.isFocused() )
		{
			if( newState.isFocused() )
			{
				m_pFocusedText = pText;
				if (!m_bReceivingUpdates)
				{
					Base::_startReceiveUpdates(this);
					m_bReceivingUpdates = true;
				}
			}
			else
			{
				m_pFocusedText = nullptr;
				if( m_bReceivingUpdates )
				{
					Base::_stopReceiveUpdates(this);
					m_bReceivingUpdates = false;
				}
			}
		}

		// Check if the change affects size or appearance of the text.

		TextData * pData = _data(pText);
		pData->matchingHeight = -1;

		bool bIdentical = true;
		bool bSizeChanged = false;

		auto checkStyle = [&](const TextStyle * pStyle)
		{
			if( !pStyle->isStateIdentical(newState, oldState) )
			{
				bIdentical = false;
				if( pStyle->size(newState) != pStyle->size(oldState) )
					bSizeChanged = true;
			}
		};

		checkStyle( _baseStyle(pText) );

		for( auto& run : pData->markup.runs )
			for( int i = 0 ; i < run.nbStyles ; i++ )
				checkStyle( run.styles[i] );

		if( bSizeChanged )
			_refresh(pText, false, true, true);
		else
		{
			pData->shaping.state = newState;			// Sizes are the same, so the glyphs are too.
			if( !bIdentical )
				_setTextDirty(pText);
		}
	}

	//____ onStyleChanged() ______________________________________________________

	void FlowTextLayout::onStyleChanged( TextItem * pText, TextStyle * pNewStyle, TextStyle * pOldStyle )
	{
		_refresh(pText, false, true, true);
	}

	//____ _refresh() ___________________________________________________________

	void FlowTextLayout::_refresh( TextItem * pText, bool bReparse, bool bReshape, bool bAllowRequestResize )
	{
		TextData * pData = _data(pText);

		if( bReparse )
		{
			pData->markup.clear();
			_parse( _text(pText), pData->markup );
		}

		int scale = _scale(pText);
		State state = _state(pText);

		if( bReparse || bReshape || scale != pData->shaping.scale )
			_shape( pText, pData, scale, state, pData->shaping );

		SizeSPX defaultSize;
		SizeSPX textSize;

		if( m_bLineWrap )
		{
			defaultSize = _layoutLines( pText, pData, pData->shaping, -1, &pData->defaultLines );
			textSize = _layoutLines( pText, pData, pData->shaping, _size(pText).w, &pData->lines );
		}
		else
		{
			defaultSize = _layoutLines( pText, pData, pData->shaping, -1, &pData->lines );
			textSize = defaultSize;
		}

		pData->scaleUsed = scale;
		pData->matchingHeight = -1;

		if (defaultSize != pData->defaultSize || textSize != pData->textSize)
		{
			pData->textSize = textSize;
			pData->defaultSize = defaultSize;
			if( bAllowRequestResize )
				_requestTextResize(pText);
		}

		_setTextDirty(pText);
	}

	//____ _layoutLines() ______________________________________________________

	// For a scale or state other than the one shaped for, as when asked for the size at another scale.

	SizeSPX FlowTextLayout::_layoutLines( const TextItem * pText, const TextData * pData, int scale, State state,
										  spx maxLineWidth, std::vector<LineInfo> * pLines ) const
	{
		if( scale == pData->shaping.scale && state == pData->shaping.state )
			return _layoutLines( pText, pData, pData->shaping, maxLineWidth, pLines );

		Shaping shaping;
		_shape( pText, pData, scale, state, shaping );
		return _layoutLines( pText, pData, shaping, maxLineWidth, pLines );
	}

	/*
		Breaks text into lines and calculates its size. Lines are wrapped if
		maxLineWidth >= 0. Line info is written to pLines if not null.

		Lines are broken where the rules of Unicode allow, or between clusters if a
		word doesn't fit. The glyphs stay as they were shaped for the whole line.
	*/

	SizeSPX FlowTextLayout::_layoutLines( const TextItem * pText, const TextData * pData, const Shaping& shaping,
										  spx maxLineWidth, std::vector<LineInfo> * pLines ) const
	{
		std::vector<LineInfo> temp;
		std::vector<LineInfo>& lines = pLines ? *pLines : temp;

		lines.clear();
		_layoutRegion( pText, pData, shaping, maxLineWidth, 0, _length(pText), lines );
		return _linesSize(lines);
	}

	//____ _linesSize() ________________________________________________________

	SizeSPX FlowTextLayout::_linesSize( const std::vector<LineInfo>& lines )
	{
		SizeSPX size;
		int nbLines = int(lines.size());

		for( int i = 0 ; i < nbLines ; i++ )
		{
			const LineInfo& line = lines[i];
			size.w = std::max( size.w, line.indent + line.width );
			size.h += i == nbLines - 1 ? line.height : line.spacing;
		}

		return alignUp(size);
	}

	//____ _relayoutRegion() ___________________________________________________

	// Replaces the lines of an edited region, from regionBegin to oldRegionEnd before the
	// edit and to regionEnd after it, and moves those after it.

	void FlowTextLayout::_relayoutRegion( const TextItem * pText, const TextData * pData, spx maxLineWidth, int regionBegin, int regionEnd,
										  int oldRegionEnd, std::vector<LineInfo>& lines ) const
	{
		int delta = regionEnd - oldRegionEnd;

		auto first = std::lower_bound( lines.begin(), lines.end(), regionBegin, [](const LineInfo& line, int ofs) { return line.begin < ofs; } );
		auto after = std::upper_bound( first, lines.end(), oldRegionEnd, [](int ofs, const LineInfo& line) { return ofs < line.begin; } );

		for( auto it = after ; it != lines.end() ; ++it )
		{
			it->begin += delta;
			it->end += delta;
		}

		std::vector<LineInfo> region;
		_layoutRegion( pText, pData, pData->shaping, maxLineWidth, regionBegin, regionEnd, region );

		auto pos = lines.erase( first, after );
		lines.insert( pos, region.begin(), region.end() );
	}

	//____ _layoutRegion() _____________________________________________________
	/*
		Lays out the paragraphs from regionBegin to regionEnd, which is a newline or the end
		of the text, and appends their lines. Lines never span paragraphs, so those of one
		paragraph only depend on it.
	*/

	void FlowTextLayout::_layoutRegion( const TextItem * pText, const TextData * pData, const Shaping& shaping, spx maxLineWidth,
										int regionBegin, int regionEnd, std::vector<LineInfo>& lines ) const
	{
		bool bWrap = maxLineWidth >= 0;
		const std::string& text = _text(pText);
		int textLen = int(text.size());
		int scale = shaping.scale;

		Cursor			cursor( this, pText, pData, scale, shaping.state );
		ClusterWalker	walker( shaping );

		spx		maxAscend, maxDescend, maxDescendGap;		// maxDescendGap includes the line gap.
		spx		eolCaretWidth;

		spx		bpMaxAscend = 0, bpMaxDescend = 0, bpMaxDescendGap = 0;
		int		breakpoint = -1;
		spx		bpWidth = 0;

		int		lineBegin = 0;
		int		prevEnd = 0;						// End of the previous cluster.
		int		nextNewline = 0;					// Offset of next newline, textLen if none.
		const uint8_t * flags = shaping.charFlags.data();
		spx		indent = 0;							// Indentation of line from its block.
		spx		width = 0;							// Width up to end of last glyph.
		spx		potentialWidth = 0;					// Width including trailing whitespace.

		// The last glyph that isn't whitespace, and at the breakpoint. Where a line breaks it is
		// measured without its kerning against the glyph after, which goes to the next line.

		int				lastGlyph = -1;
		const Segment *	pLastSeg = nullptr;
		int				bpLastGlyph = -1;
		const Segment *	pBpLastSeg = nullptr;

		auto kerningAtBreak = [&]( int glyph, const Segment * pSeg ) -> spx
		{
			if( glyph < 0 || !pSeg || pSeg->bTab || pSeg->bSubstitute || !pSeg->pFont || (pSeg->level & 1) )
				return 0;

			const ShapedGlyph& g = shaping.glyphs[glyph];
			return pSeg->pFont->advance( g.id, pSeg->size ) - g.advance;
		};

		auto startLine = [&](int ofs, bool bWrapped)
		{
			lineBegin = ofs;

			const Block * pBlock = _blockAt(pData, ofs);
			indent = pBlock ? ptsToSpx( pBlock->indent + (bWrapped ? pBlock->wrapIndent : 0), scale ) : 0;

			cursor.moveTo(ofs);
			cursor.sync();

			const FontMetrics& metrics = cursor.metrics();
			maxAscend = metrics.ascend;
			maxDescend = metrics.descend;
			maxDescendGap = maxDescend + metrics.lineGap;
			eolCaretWidth = _eolCaretWidth(metrics, scale);

			width = 0;
			potentialWidth = 0;
			breakpoint = -1;
			lastGlyph = -1;
			pLastSeg = nullptr;
			prevEnd = ofs;

			// Newlines in substituted runs are displayed as their substitute.

			auto nl = text.find('\n', ofs);
			while( nl != std::string::npos )
			{
				const Run * pRun = _runAt(pData, int(nl));
				if( !pRun || !pRun->substitute )
					break;
				nl = text.find('\n', pRun->end);
			}
			nextNewline = (nl == std::string::npos || int(nl) >= regionEnd) ? textLen : int(nl);

			walker.seek(ofs);
		};

		auto finishLine = [&](int end, spx lineWidth, bool bHardBreak)
		{
			spx height = maxAscend + maxDescend;
			spx spacing = align( (maxAscend + maxDescendGap) * (bHardBreak ? m_hardLineSpacing : m_softLineSpacing) );

			auto& paragraphs = shaping.paragraphs;
			auto it = std::upper_bound( paragraphs.begin(), paragraphs.end(), lineBegin, [](int ofs, const std::pair<int,uint8_t>& p) { return ofs < p.first; } );
			uint8_t level = it == paragraphs.begin() ? 0 : (it-1)->second;

			lines.push_back( { lineBegin, end, lineWidth, height, maxAscend, spacing, indent, level, !bHardBreak } );
		};

		startLine(regionBegin, false);

		while( true )
		{
			bool bCluster = walker.valid() && walker.begin < regionEnd;
			int clusterBeg = bCluster ? walker.begin : textLen;

			// Handle hard line break

			if( nextNewline < textLen && nextNewline < clusterBeg )
			{
				finishLine( nextNewline + 1, width + eolCaretWidth, true );
				startLine( nextNewline + 1, false );
				continue;
			}

			// Handle end of text

			if( !bCluster )
			{
				finishLine( regionEnd < textLen ? regionEnd + 1 : textLen + 1, width + eolCaretWidth, true );
				break;
			}

			const Segment& seg = * walker.pSegment;

			// A line may break before this cluster, or in the hidden text before it.

			if( walker.begin > lineBegin )
			{
				for( int i = std::max(prevEnd, lineBegin + 1) ; i <= walker.begin ; i++ )
				{
					if( flags[i] & c_lineBreak )
					{
						breakpoint = walker.begin;
						bpWidth = width;
						bpLastGlyph = lastGlyph;
						pBpLastSeg = pLastSeg;
						bpMaxAscend = maxAscend;
						bpMaxDescend = maxDescend;
						bpMaxDescendGap = maxDescendGap;
						break;
					}
				}
			}
			prevEnd = walker.end;

			maxAscend = std::max( maxAscend, seg.ascend );
			maxDescend = std::max( maxDescend, seg.descend );
			maxDescendGap = std::max( maxDescendGap, seg.descend + seg.lineGap );
			eolCaretWidth = _eolCaretWidth( FontMetrics{ seg.ascend, seg.descend }, scale );

			// Add cluster

			char32_t	first = seg.bTab ? '\t' : Utf8::codepointAt(text, walker.begin);
			bool		bWhitespace = !seg.bSubstitute && _isWhitespace(first);
			spx			advance = seg.bTab ? _tabWidthSPX(seg.whitespaceAdvance, potentialWidth) : walker.advance;

			spx preGlyphWidth = width;
			int preLastGlyph = lastGlyph;
			const Segment * pPreLastSeg = pLastSeg;

			potentialWidth += advance;
			if( !bWhitespace && advance > 0 )
			{
				width = potentialWidth;
				if( !seg.bTab )
				{
					lastGlyph = walker.endGlyph - 1;
					pLastSeg = &seg;
				}
			}

			// Handle soft line break

			if( bWrap && width > maxLineWidth - indent - eolCaretWidth )
			{
				int lineEnd;

				if( breakpoint >= 0 )
				{
					lineEnd = breakpoint;
					width = bpWidth + kerningAtBreak( bpLastGlyph, pBpLastSeg );
					maxAscend = bpMaxAscend;
					maxDescend = bpMaxDescend;
					maxDescendGap = bpMaxDescendGap;
				}
				else if( preGlyphWidth > 0 )
				{
					lineEnd = walker.begin;
					width = preGlyphWidth + kerningAtBreak( preLastGlyph, pPreLastSeg );		// A word broken, as a long URL.
				}
				else
				{
					// Cluster wider than line, we have to keep it anyway. Trailing whitespace
					// takes no space so we keep that too instead of starting next line with it.

					lineEnd = walker.end;
					width += kerningAtBreak( lastGlyph, pLastSeg );
					while( lineEnd < textLen && (text[lineEnd] == ' ' || text[lineEnd] == '\t') )
						lineEnd++;
				}

				// No soft break if line ends here anyway.

				if( lineEnd < textLen && text[lineEnd] != '\n' )
				{
					finishLine( lineEnd, width + eolCaretWidth, false );
					startLine( lineEnd, true );
					continue;
				}
			}

			walker.next();
		}
	}

	//____ _visualClusters() ___________________________________________________
	/*
		The clusters of a line in the order they are displayed, left to right. Levels of
		right-to-left text are reversed by rule L2 of the bidi algorithm, after whitespace
		at the end of the line is given the level of the paragraph (L1).

		Lines justified (Alignment::Justify of alignX, bJustify) are stretched to the width
		of the text area by widening the spaces between words, except the last line of a
		paragraph. Spaces at the end of the line and before a tab are left as they are, as are
		lines without spaces. Returns the width of the line, as stretched.
	*/

	spx FlowTextLayout::_visualClusters( const TextItem * pText, const LineInfo * pLine, ClusterBuffer& clusters, bool bJustify ) const
	{
		clusters.clear();

		const TextData *	pData = _data(pText);
		const std::string&	text = _text(pText);
		const Shaping&		shaping = pData->shaping;
		int				textLen = int(shaping.charFlags.size());

		LocalVector<uint8_t,256>	levels;

		ClusterWalker walker( shaping );
		for( walker.seek(pLine->begin) ; walker.valid() && walker.begin < pLine->end && walker.begin < textLen ; walker.next() )
		{
			clusters.push_back( { walker.begin, walker.end, walker.firstGlyph, walker.endGlyph, 0, walker.advance, walker.pSegment, false, 0 } );
			levels.push_back( walker.pSegment->level );
		}

		int nbClusters = int(clusters.size());
		if( nbClusters == 0 )
			return 0;

		// L1: trailing whitespace takes the level of the paragraph.

		int trailingBegin = textLen;					// Where whitespace at the end of the line begins.

		for( int i = nbClusters - 1 ; i >= 0 ; i-- )
		{
			const VisualCluster& c = clusters[i];
			if( c.pSegment->bSubstitute || (!c.pSegment->bTab && text[c.begin] != ' ') )
				break;
			levels[i] = pLine->level;
			trailingBegin = c.begin;
		}

		// Where a justified line stretches, between the last tab and the trailing whitespace: spaces,
		// and after letters of scripts written without spaces followed by another. Marked in the
		// order of the text, as a gap is after a letter in the text.

		LocalVector<uint8_t,256>	stretch;
		int nbStretch = 0;

		bJustify = bJustify && m_alignX == Alignment::Justify && pLine->bSoftBreak;
		if( bJustify )
		{
			stretch.assign( nbClusters, 0 );
			for( int i = 0 ; i < nbClusters && clusters[i].begin < trailingBegin ; i++ )
			{
				if( clusters[i].pSegment->bTab )
				{
					std::fill( stretch.begin(), stretch.begin() + i, 0 );
					nbStretch = 0;
				}
				else if( _isStretchableSpace(text, clusters[i]) ||
						 (i + 1 < nbClusters && clusters[i+1].begin < trailingBegin && _isLetterGap(text, clusters[i], clusters[i+1])) )
				{
					stretch[i] = 1;
					nbStretch++;
				}
			}
		}

		uint8_t maxLevel = 0;
		uint8_t minOddLevel = 255;

		for( int i = 0 ; i < nbClusters ; i++ )
		{
			maxLevel = std::max( maxLevel, levels[i] );
			if( levels[i] & 1 )
				minOddLevel = std::min( minOddLevel, levels[i] );
		}

		// L2: reverse every run at or above each level, from the highest down to the lowest odd.

		if( minOddLevel != 255 )
		{
			for( int level = maxLevel ; level >= minOddLevel ; level-- )
			{
				int i = 0;
				while( i < nbClusters )
				{
					if( levels[i] < level )
					{
						i++;
						continue;
					}

					int j = i;
					while( j < nbClusters && levels[j] >= level )
						j++;

					std::reverse( clusters.begin() + i, clusters.begin() + j );
					std::reverse( levels.begin() + i, levels.begin() + j );
					if( !stretch.empty() )
						std::reverse( stretch.begin() + i, stretch.begin() + j );
					i = j;
				}
			}
		}

		// Positions, with tabs to the next tab stop from the left end of the line.

		spx x = 0;
		for( int i = 0 ; i < nbClusters ; i++ )
		{
			VisualCluster& c = clusters[i];
			c.level = levels[i];
			c.bRightToLeft = (levels[i] & 1) != 0;
			c.x = x;
			if( c.pSegment->bTab )
				c.width = _tabWidthSPX( c.pSegment->whitespaceAdvance, x );
			x += c.width;
		}

		// Stretch a justified line, sharing out what is missing up to the width of the text area.

		spx missing = _size(pText).w - pLine->indent - pLine->width;

		if( nbStretch > 0 && missing > 0 )
		{
			spx share = missing / nbStretch;
			spx rest = missing % nbStretch;

			x = 0;
			for( int i = 0 ; i < nbClusters ; i++ )
			{
				VisualCluster& c = clusters[i];
				c.x = x;
				if( stretch[i] )
				{
					c.width += share;
					if( rest > 0 )
					{
						c.width++;
						rest--;
					}
				}
				x += c.width;
			}
		}

		return x;
	}

	//____ _isStretchableSpace() ________________________________________________

	// Spaces between words that justified lines widen: spaces and no-break spaces.

	bool FlowTextLayout::_isStretchableSpace( const std::string& text, const VisualCluster& c )
	{
		if( c.pSegment->bSubstitute || c.pSegment->bTab )
			return false;
		char32_t ch = Utf8::codepointAt( text, c.begin );
		return ch == ' ' || ch == 0xA0;
	}

	//____ _isLetterGap() _____________________________________________________

	// Between two letters of scripts written without spaces, like Chinese, which justified
	// lines widen as they have no spaces to.

	bool FlowTextLayout::_isLetterGap( const std::string& text, const VisualCluster& c, const VisualCluster& next )
	{
		if( c.pSegment->bSubstitute || c.pSegment->bTab || next.pSegment->bSubstitute || next.pSegment->bTab )
			return false;
		return Unicode::isWrittenWithoutSpaces( Utf8::codepointAt( text, c.begin ) ) && Unicode::isWrittenWithoutSpaces( Utf8::codepointAt( text, next.begin ) );
	}

	//____ _visualLineX() _______________________________________________________

	// Where the left end of a line is drawn, from the left of the text area. Lines of
	// right-to-left paragraphs are placed by their right end, as the whitespace at their
	// end, which is left out of their width, is displayed to the left.

	spx FlowTextLayout::_visualLineX( const LineInfo * pLine, spx canvasWidth, spx visualWidth ) const
	{
		spx x = _linePosX( pLine, canvasWidth );
		if( pLine->level & 1 )
			x += pLine->width - visualWidth;
		return x;
	}

	//____ _clusterCells() _____________________________________________________

	// A cluster of more than one grapheme, like a ligature, is split into cells of the
	// same width, one per grapheme, so the caret can go between them. Writes the byte
	// offsets where the cells begin and returns their number.

	int FlowTextLayout::_clusterCells( const Shaping& shaping, int begin, int end, int * pCellStarts, int maxCells )
	{
		pCellStarts[0] = begin;

		const uint8_t * pFlags = shaping.charFlags.data();

		int nbCells = 1;
		for( int i = begin + 1 ; i < end && nbCells < maxCells ; i++ )
		{
			if( pFlags[i] & c_graphemeStart )
				pCellStarts[nbCells++] = i;
		}
		return nbCells;
	}

	//____ _nextGrapheme() _____________________________________________________

	// Offset of the grapheme cluster following the one at ofs, or the length of the text.

	int FlowTextLayout::_nextGrapheme( const TextData * pData, int ofs ) const
	{
		const auto& flags = pData->shaping.charFlags;
		int len = int(flags.size());

		ofs++;
		while( ofs < len && !(flags[ofs] & c_graphemeStart) )
			ofs++;

		return std::min(ofs, len);
	}

	//____ _prevGrapheme() _____________________________________________________

	// Offset of the grapheme cluster before ofs, or 0. Beyond the text, as the end of the last
	// line is, the virtual terminator at the length of the text is before it.

	int FlowTextLayout::_prevGrapheme( const TextData * pData, int ofs ) const
	{
		const auto& flags = pData->shaping.charFlags;
		int len = int(flags.size());

		if( ofs > len )
			return len;

		ofs--;
		while( ofs > 0 && !(flags[ofs] & c_graphemeStart) )
			ofs--;

		return std::max(ofs, 0);
	}

	//____ _isWordAt() _________________________________________________________

	// True if the word beginning at ofs is made of letters or numbers, not whitespace or punctuation.

	bool FlowTextLayout::_isWordAt( const std::string& text, int ofs ) const
	{
		return ofs < int(text.size()) && Unicode::isWordChar( Utf8::codepointAt(text, ofs) );
	}

	//____ _eolCaretWidth() ____________________________________________________

	spx FlowTextLayout::_eolCaretWidth( const FontMetrics& metrics, int scale ) const
	{
		Caret * pCaret = _caret();
		if( !pCaret )
			return 0;

		SizeSPX eolCellSize(1, metrics.ascend + metrics.descend);
		spx w = pCaret->eolWidth(eolCellSize, scale);
		return alignUp(std::max(w, eolCellSize.w));
	}

	//____ _caret() ____________________________________________________________

	Caret * FlowTextLayout::_caret() const
	{
		return m_pCaret ? m_pCaret.rawPtr() : Base::defaultCaret().rawPtr();
	}

	//____ _runAt() ____________________________________________________________

	const FlowTextLayout::Run * FlowTextLayout::_runAt( const TextData * pData, int ofs ) const
	{
		const auto& runs = pData->markup.runs;
		auto it = std::upper_bound( runs.begin(), runs.end(), ofs, [](int ofs, const Run& run) { return ofs < run.end; } );

		if( it != runs.end() && it->begin <= ofs )
			return &(*it);

		return nullptr;
	}

	//____ _blockAt() __________________________________________________________

	const FlowTextLayout::Block * FlowTextLayout::_blockAt( const TextData * pData, int ofs ) const
	{
		const auto& blocks = pData->markup.blocks;
		auto it = std::upper_bound( blocks.begin(), blocks.end(), ofs, [](int ofs, const Block& block) { return ofs < block.end; } );

		if( it != blocks.end() && it->begin <= ofs )
			return &(*it);

		return nullptr;
	}

	//____ _skipHidden() _______________________________________________________

	// Moves offset out of hidden or substituted run it is within (not at the edge of).

	int FlowTextLayout::_skipHidden( const TextData * pData, int ofs, bool bForward ) const
	{
		const Run * pRun = _runAt(pData, ofs);

		if( pRun && (pRun->bHidden || pRun->substitute) && ofs > pRun->begin )
			return bForward ? pRun->end : pRun->begin;

		return ofs;
	}

	//____ _skipHiddenForward() ________________________________________________

	// Moves offset to end of any hidden runs beginning at or containing it.

	int FlowTextLayout::_skipHiddenForward( const TextData * pData, int ofs ) const
	{
		const Run * pRun = _runAt(pData, ofs);
		while( pRun && pRun->bHidden )
		{
			ofs = pRun->end;
			pRun = _runAt(pData, ofs);
		}
		return ofs;
	}

	//____ _skipHiddenBackward() _______________________________________________

	// Moves offset to beginning of any hidden runs ending at or containing it.

	int FlowTextLayout::_skipHiddenBackward( const TextData * pData, int ofs ) const
	{
		while( ofs > 0 )
		{
			const Run * pRun = _runAt(pData, ofs-1);
			if( !pRun || !pRun->bHidden )
				break;
			ofs = pRun->begin;
		}
		return ofs;
	}

	//____ rectForRange() _________________________________________________________

	RectSPX FlowTextLayout::rectForRange( const TextItem * pText, int ofs, int length ) const
	{
		RectBuffer rects;
		_rangeRects( pText, ofs, ofs + length, rects );

		if( rects.empty() )
			return RectSPX();

		RectSPX bounds = rects[0];
		for( auto& r : rects )
			bounds.growToContain(r);
		return bounds;
	}

	//____ rectForCaret() ______________________________________________________

	// Includes left/right margin where applicable.

	RectSPX FlowTextLayout::rectForCaret( const TextItem * pText ) const
	{
		Caret * pCaret = _caret();
		if( !_caretVisible(pText) || !pCaret )
			return RectSPX();

		return pCaret->dirtyRect( _caretRect(pText, _caretOfs(pText) ), _scale(pText) );
	}

	//____ rectForCaretWithMargin() ______________________________________________

	RectSPX FlowTextLayout::rectForCaretWithMargin( const TextItem * pText, int whitespacesBeforeAfter ) const
	{
		Caret * pCaret = _caret();
		if( !_caretVisible(pText) || !pCaret )
			return RectSPX();

		RectSPX cursorRect = pCaret->dirtyRect( _caretRect(pText, _caretOfs(pText) ), _scale(pText) );

		TextAttr		baseAttr;
		_baseStyle(pText)->exportAttr( _state(pText), &baseAttr, _scale(pText) );

		spx whitespace = baseAttr.pFont->metrics(baseAttr.size).whitespaceAdvance;

		cursorRect.x -= whitespace * whitespacesBeforeAfter;
		cursorRect.w += whitespace * whitespacesBeforeAfter*2;

		spx maxLength = _size(pText).w;

		limit( cursorRect.x, 0, maxLength );
		limit( cursorRect.w, 0, maxLength - cursorRect.x );

		return cursorRect;
	}


	//____ textDirection() ____________________________________________________

	Direction FlowTextLayout::textDirection( TextItem * pText, int charOfs ) const
	{
		const auto& segments = _data(pText)->shaping.segments;
		auto it = std::upper_bound( segments.begin(), segments.end(), charOfs, [](int ofs, const Segment& seg) { return ofs < seg.end; } );

		if( it != segments.end() && it->begin <= charOfs )
			return (it->level & 1) ? Direction::Left : Direction::Right;

		int line = charLine( pText, charOfs );
		return (line >= 0 && (_data(pText)->lines[line].level & 1)) ? Direction::Left : Direction::Right;
	}

	//____ caretToPos() _____________________________________________________

	int FlowTextLayout::caretToPos( TextItem * pText, CoordSPX pos, spx& wantedLineOfs ) const
	{
		CaretSide side = CaretSide::Auto;
		return caretToPos( pText, pos, wantedLineOfs, side );
	}

	int FlowTextLayout::caretToPos( TextItem * pText, CoordSPX pos, spx& wantedLineOfs, CaretSide& side ) const
	{
		wantedLineOfs = -1;

		int line = _lineAtPosY(pText, pos.y, SelectMode::Closest );
		return  _charAtPosX(pText, line, pos.x, SelectMode::ClosestBegin, &side );
	}

	//____ caretUp() ___________________________________________________________

	int FlowTextLayout::caretUp( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		CaretSide side = CaretSide::Auto;
		return caretUp( pText, charOfs, wantedLineOfs, side );
	}

	int FlowTextLayout::caretUp( TextItem * pText, int charOfs, spx& wantedLineOfs, CaretSide& side ) const
	{
		int line = charLine(pText, charOfs );

		if( line > 0 )
		{
			if( wantedLineOfs == -1 )
				wantedLineOfs = _charPosX( pText, charOfs, side );

			charOfs = _charAtPosX(pText, line-1, wantedLineOfs, SelectMode::ClosestBegin, &side );
		}
		return charOfs;
	}

	//____ caretDown() _________________________________________________________

	int FlowTextLayout::caretDown( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		CaretSide side = CaretSide::Auto;
		return caretDown( pText, charOfs, wantedLineOfs, side );
	}

	int FlowTextLayout::caretDown( TextItem * pText, int charOfs, spx& wantedLineOfs, CaretSide& side ) const
	{
		int line = charLine(pText, charOfs );

		if( line >= 0 && line < int(_data(pText)->lines.size())-1 )
		{
			if( wantedLineOfs == -1 )
				wantedLineOfs = _charPosX( pText, charOfs, side );

			charOfs = _charAtPosX(pText, line+1, wantedLineOfs, SelectMode::ClosestBegin, &side );
		}
		return charOfs;
	}

	//____ caretLeft() _________________________________________________________

	int FlowTextLayout::caretLeft( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		wantedLineOfs = -1;
		CaretSide side = CaretSide::Auto;
		return _caretStep( pText, charOfs, side, false, false );
	}

	int FlowTextLayout::caretLeft( TextItem * pText, int charOfs, spx& wantedLineOfs, CaretSide& side ) const
	{
		wantedLineOfs = -1;
		return _caretStep( pText, charOfs, side, false, true );
	}

	//____ caretRight() ________________________________________________________

	int FlowTextLayout::caretRight( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		wantedLineOfs = -1;
		CaretSide side = CaretSide::Auto;
		return _caretStep( pText, charOfs, side, true, false );
	}

	int FlowTextLayout::caretRight( TextItem * pText, int charOfs, spx& wantedLineOfs, CaretSide& side ) const
	{
		wantedLineOfs = -1;
		return _caretStep( pText, charOfs, side, true, true );
	}

	//____ insertionOffset() ___________________________________________________
	/*
		Text typed where the direction changes goes with the character of its own direction
		at the place of the caret, so that it shows there. With the caret at the left end of
		an Arabic word in English text, Latin letters go before the word and Arabic letters
		after it, at its end on the left.
	*/

	int FlowTextLayout::insertionOffset( TextItem * pText, int caretOfs, CaretSide side, std::string_view text ) const
	{
		int direction = Unicode::firstStrongDirection(text);
		if( direction < 0 )
			return caretOfs;

		int line = charLine( pText, caretOfs );
		if( line < 0 )
			return caretOfs;

		const TextData * pData = _data(pText);
		const LineInfo * pLine = &pData->lines[line];

		ClusterBuffer clusters;
		spx visualWidth = _visualClusters( pText, pLine, clusters );
		spx lineX = _visualLineX( pLine, _size(pText).w, visualWidth );

		if( clusters.empty() )
			return caretOfs;

		int firstOfs = clusters.front().begin;
		for( auto& c : clusters )
			firstOfs = std::min( firstOfs, c.begin );

		// Direction of the character the caret goes with, -1 if none.

		auto characterDirection = [&]( int ofs, CaretSide s, spx& x )
		{
			spx cellX, cellWidth;
			bool bRtl;
			bool bCur = _locateIn( pText, pLine, clusters, lineX, ofs, s, x, cellX, cellWidth, bRtl );
			return (bCur || ofs > firstOfs) ? int(bRtl) : -1;
		};

		spx caretX;
		if( characterDirection( caretOfs, side, caretX ) == direction )
			return caretOfs;

		// Another offset at the same place, with a character of the direction of the text.

		int lastCaretPos = _lastCaretPos( pData, pLine );
		for( auto& c : clusters )
		{
			int cells[c_maxClusterCells];
			int nbCells = (c.pSegment->bSubstitute || c.pSegment->bTab) ? (cells[0] = c.begin, 1) : _clusterCells( pData->shaping, c.begin, c.end, cells, c_maxClusterCells );

			for( int cell = 0 ; cell <= nbCells ; cell++ )
			{
				int ofs = cell < nbCells ? cells[cell] : c.end;
				if( ofs > lastCaretPos || ofs == caretOfs )
					continue;

				for( CaretSide s : { CaretSide::Before, CaretSide::After } )
				{
					spx x;
					if( characterDirection( ofs, s, x ) == direction && x == caretX )
						return ofs;
				}
			}
		}

		return caretOfs;
	}

	//____ caretPrevChar() ____________________________________________________

	// The grapheme before in the text, whatever direction it is displayed in, for erasing
	// with Backspace. Hidden runs take no space, so they are stepped over as with caretLeft().

	int FlowTextLayout::caretPrevChar( TextItem * pText, int charOfs ) const
	{
		const TextData * pData = _data(pText);

		charOfs = _skipHiddenBackward( pData, charOfs );
		if( charOfs > 0 )
		{
			charOfs = _skipHidden( pData, _prevGrapheme( pData, charOfs ), false );
			charOfs = _skipHiddenBackward( pData, charOfs );
		}
		return charOfs;
	}

	//____ caretNextChar() ____________________________________________________

	int FlowTextLayout::caretNextChar( TextItem * pText, int charOfs ) const
	{
		const TextData * pData = _data(pText);

		charOfs = _skipHiddenForward( pData, charOfs );
		if( charOfs < _length(pText) )
		{
			charOfs = _skipHidden( pData, _nextGrapheme( pData, charOfs ), true );
			charOfs = _skipHiddenForward( pData, charOfs );
		}
		return charOfs;
	}

	//____ caretHome() ________________________________________________________

	int FlowTextLayout::caretHome( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		int line = charLine( pText, charOfs );

		if( line >= 0 )
			charOfs = _data(pText)->lines[line].begin;

		wantedLineOfs = -1;
		return charOfs;
	}

	//____ caretEnd() ________________________________________________________

	int FlowTextLayout::caretEnd( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		int line = charLine( pText, charOfs );

		if( line >= 0 )
		{
			const LineInfo& lineInfo = _data(pText)->lines[line];
			charOfs = _skipHidden( _data(pText), _prevGrapheme( _data(pText), lineInfo.end ), false );
		}
		wantedLineOfs = -1;
		return charOfs;
	}

	//____ caretPrevWord() _____________________________________________________

	// To the beginning of the word before, skipping whitespace and punctuation, but not
	// past a newline.

	int FlowTextLayout::caretPrevWord( TextItem * pText, int charOfs ) const
	{
		const TextData *	pData = _data(pText);
		const std::string&	text = _text(pText);
		const auto&			flags = pData->shaping.charFlags;

		if( charOfs <= 0 )
			return 0;

		int ofs = _prevGrapheme( pData, charOfs );
		if( text[ofs] == '\n' )
			return ofs;

		while( true )
		{
			while( ofs > 0 && !(flags[ofs] & c_wordStart) )
				ofs--;

			if( ofs == 0 || _isWordAt(text, ofs) || text[ofs-1] == '\n' )
				break;

			ofs--;
			if( text[ofs] == '\n' )
				return ofs + 1;
		}

		return _skipHidden( pData, ofs, false );
	}

	//____ caretNextWord() _____________________________________________________

	// To the beginning of the next word, skipping whitespace and punctuation, but
	// stopping at the end of a line.

	int FlowTextLayout::caretNextWord( TextItem * pText, int charOfs ) const
	{
		const TextData *	pData = _data(pText);
		const std::string&	text = _text(pText);
		const auto&			flags = pData->shaping.charFlags;
		int					len = int(text.size());

		if( charOfs >= len )
			return len;

		if( text[charOfs] == '\n' )
			return charOfs + 1;

		int ofs = charOfs;
		do
		{
			ofs++;
			while( ofs < len && !(flags[ofs] & c_wordStart) )
				ofs++;
		}
		while( ofs < len && text[ofs] != '\n' && !_isWordAt(text, ofs) );

		return _skipHidden( pData, ofs, true );
	}

	//____ linkAt() ____________________________________________________________

	TextLink_p FlowTextLayout::linkAt( const TextItem * pText, int charOfs ) const
	{
		const Run * pRun = _runAt( _data(pText), charOfs );

		if( pRun )
		{
			if( pRun->pLink )
				return pRun->pLink;

			for( int i = pRun->nbStyles-1 ; i >= 0 ; i-- )
				if( pRun->styles[i]->link() )
					return pRun->styles[i]->link();
		}

		return _baseStyle(pText)->link();
	}

	//____ defaultSize() _________________________________________________________

	SizeSPX FlowTextLayout::defaultSize( const TextItem * pText, int scale ) const
	{
		const TextData * pData = _data(pText);

		if (scale != pData->scaleUsed )
			return _layoutLines( pText, pData, scale, _state(pText), -1, nullptr );

		return pData->defaultSize;
	}

	//____ matchingWidth() _________________________________________________________

	spx FlowTextLayout::matchingWidth( const TextItem * pText, spx height, int scale ) const
	{
		return defaultSize(pText, scale).w;
	}

	//____ matchingHeight() ________________________________________________________

	spx FlowTextLayout::matchingHeight( const TextItem * pText, spx width, int scale ) const
	{
		const TextData * pData = _data(pText);

		// Without line wrap the width doesn't matter, so the height only changes
		// with the text, its styles or its state. Containers ask for it at every
		// level of a layout, so we keep it until then.

		if( !m_bLineWrap )
		{
			if( scale == pData->scaleUsed )
			{
				if( pData->matchingHeight < 0 )
					const_cast<TextData*>(pData)->matchingHeight = _layoutLines( pText, pData, scale, _state(pText), -1, nullptr ).h;

				return pData->matchingHeight;
			}

			return _layoutLines( pText, pData, scale, _state(pText), -1, nullptr ).h;
		}

		return _layoutLines( pText, pData, scale, _state(pText), width, nullptr ).h;
	}

	//____ _linePosX() _______________________________________________________________

	spx FlowTextLayout::_linePosX( const LineInfo * pLine, spx canvasWidth ) const
	{
		// Begin is where lines begin and End where they end, the left and right of left-to-right
		// paragraphs and the other way around for right-to-left ones. Indentation is from where
		// lines begin. Justified lines are stretched from where they begin (_visualClusters()).

		bool bRightToLeft = (pLine->level & 1) != 0;

		switch( m_alignX )
		{
			case Alignment::Begin:
			case Alignment::Justify:
			default:
				return bRightToLeft ? canvasWidth - pLine->indent - pLine->width : pLine->indent;
			case Alignment::Center:
				if( bRightToLeft )
					return Util::align((canvasWidth - pLine->indent - pLine->width) / 2);
				return pLine->indent + Util::align((canvasWidth - pLine->indent - pLine->width) / 2);
			case Alignment::End:
				return bRightToLeft ? 0 : canvasWidth - pLine->width;
		}
	}

	//____ _linePosY() _______________________________________________________________

	spx FlowTextLayout::_linePosY( const TextData * pData, int line, spx canvasHeight ) const
	{
		spx ofsY = _textPosY( pData, canvasHeight );

		for( int i = 0 ; i < line ; i++ )
			ofsY += pData->lines[i].spacing;

		return ofsY;
	}

	//____ _textPosY() _____________________________________________________________

	spx	FlowTextLayout::_textPosY( const TextData * pData, spx canvasHeight ) const
	{
		switch( m_alignY )
		{
			case Alignment::Begin:
			case Alignment::Justify:		// Means nothing for lines, which are not stretched apart.
			default:
				return 0;
			case Alignment::Center:
				return Util::align((canvasHeight - pData->textSize.h) / 2);
			case Alignment::End:
				return canvasHeight - pData->textSize.h;
		}
	}

	//____ _charPosX() _________________________________________________________

	spx FlowTextLayout::_charPosX( const TextItem * pText, int charOfs, CaretSide side ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return 0;

		spx caretX, cellX, cellWidth;
		bool bRightToLeft;
		_locate( pText, line, charOfs, side, caretX, cellX, cellWidth, bRightToLeft );
		return caretX;
	}

	//____ _lineAtPosY() _______________________________________________________

	int FlowTextLayout::_lineAtPosY( const TextItem * pText, spx posY, SelectMode mode ) const
	{
		const TextData * pData = _data(pText);
		const LineInfo * pLine = pData->lines.data();
		int nbLines = int(pData->lines.size());

		spx linePosY = _textPosY( pData, _size(pText).h );

		if( posY < linePosY )
		{
			if( mode == SelectMode::Marked )
				return -1;

			return 0;
		}

		switch( mode )
		{
			case SelectMode::ClosestBegin:
			{
				spx prevBeg = linePosY;
				linePosY += pLine[0].spacing;

				for( int i = 1 ; i < nbLines ; i++ )
				{
					spx beg = linePosY;

					if( posY <= beg )
					{
						if( posY - prevBeg < beg - posY )
							return i-1;
						else
							return i;
					}
					prevBeg = beg;
					linePosY += pLine[i].spacing;
				}
				return nbLines-1;
			}
			case SelectMode::ClosestEnd:
			{
				spx prevEnd = linePosY + pLine[0].height;
				linePosY += pLine[0].spacing;

				for( int i = 1 ; i < nbLines ; i++ )
				{
					spx end = linePosY + pLine[i].height;

					if( posY <= end )
					{
						if( posY - prevEnd < end - posY )
							return i-1;
						else
							return i;
					}
					prevEnd = end;
					linePosY += pLine[i].spacing;
				}
				return nbLines-1;
			}
			default:
			case SelectMode::Closest:
			case SelectMode::Marked:
			{
				for( int i = 0 ; i < nbLines ; i++ )
				{
					if( posY >= linePosY && posY < linePosY + pLine[i].height )
						return i;

					linePosY += pLine[i].spacing;
				}

				if( mode == SelectMode::Closest )
					return nbLines-1;

				return -1;
			}
		}
	}

	//____ _charAtPosX() _______________________________________________________

	int FlowTextLayout::_charAtPosX( const TextItem * pText, int line, spx posX, SelectMode mode, CaretSide * pSide ) const
	{
		// The caret goes with the character the position is in, at the edge closest.

		CaretSide dummy;
		CaretSide& side = pSide ? *pSide : dummy;
		side = CaretSide::Auto;

		const TextData * pData = _data(pText);
		const LineInfo * pLine = &pData->lines[line];

		int lastCaretPos = _lastCaretPos( pData, pLine );

		ClusterBuffer clusters;
		spx visualWidth = _visualClusters( pText, pLine, clusters );
		spx lineX = _visualLineX( pLine, _size(pText).w, visualWidth );

		if( clusters.empty() )
			return mode == SelectMode::Marked ? -1 : pLine->begin;

		// Go through the cells of the line left to right. Each has an offset at its left and
		// its right edge, which in right-to-left text is the one following it.

		bool bFirst = true;
		for( auto& c : clusters )
		{
			int cells[c_maxClusterCells];
			int nbCells = (c.pSegment->bSubstitute || c.pSegment->bTab) ? (cells[0] = c.begin, 1) : _clusterCells( pData->shaping, c.begin, c.end, cells, c_maxClusterCells );

			for( int k = 0 ; k < nbCells ; k++ )
			{
				int cell = c.bRightToLeft ? nbCells - 1 - k : k;
				int next = cell + 1 < nbCells ? cells[cell+1] : c.end;

				spx left, right;
				_cellSpan( c.width, nbCells, cell, c.bRightToLeft, left, right );
				left += lineX + c.x;
				right += lineX + c.x;

				int leftOfs = std::min( c.bRightToLeft ? next : cells[cell], lastCaretPos );
				int rightOfs = std::min( c.bRightToLeft ? cells[cell] : next, lastCaretPos );

				// The side the caret takes at each edge of the cell to go with its character:
				// before the offset following the cell, after the offset of the cell. Past the
				// last place of the line it goes with the character before.

				CaretSide leftSide = (c.bRightToLeft || leftOfs < cells[cell]) ? CaretSide::Before : CaretSide::After;
				CaretSide rightSide = (c.bRightToLeft && rightOfs == cells[cell]) ? CaretSide::After : CaretSide::Before;

				// Left of the line.

				if( bFirst && posX < left )
				{
					side = leftSide;
					return mode == SelectMode::Marked ? -1 : leftOfs;
				}
				bFirst = false;

				if( right >= posX )
				{
					switch( mode )
					{
						case SelectMode::ClosestBegin:
						case SelectMode::ClosestEnd:
							if( posX - left <= right - posX )
							{
								side = leftSide;
								return leftOfs;
							}
							side = rightSide;
							return rightOfs;
						case SelectMode::Closest:
						case SelectMode::Marked:
						default:
							return cells[cell];
					}
				}

				if( &c == &clusters.back() && k == nbCells - 1 )
				{
					side = rightSide;
					return mode == SelectMode::Marked ? -1 : rightOfs;		// Right of the line.
				}
			}
		}

		return lastCaretPos;
	}

} // namespace wg
