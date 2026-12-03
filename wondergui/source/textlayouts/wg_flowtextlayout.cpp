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
		m_placement				= bp.placement;

		m_selectionBackBlend	= bp.selectionBackBlend;
		m_selectionBackColor	= bp.selectionBackColor;
		m_selectionCharBlend	= bp.selectionCharBlend;
		m_selectionCharColor	= bp.selectionCharColor;

		m_softLineSpacing		= bp.lineSpacing;
		m_hardLineSpacing		= bp.lineSpacing + bp.paragraphSpacing;
		m_bAutoEllipsis			= bp.autoEllipsis;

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
			pData->defaultSize = _layoutLines( pText, pData, pData->shaping, -1, nullptr );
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

	//____ _shape() ___________________________________________________________
	/*
		Shapes the text into segments of glyphs. The text is split where the font or
		its size changes, at hidden and substituted runs and at control characters.
		Each part is shaped with fallback, giving a segment for each font used.

		Styles that change neither font nor size, like colors, don't split the text,
		so letters of a word in different colors are still shaped together.
	*/

	void FlowTextLayout::_shape( const TextItem * pText, const TextData * pData, int scale, State state, Shaping& shaping ) const
	{
		shaping.clear();
		shaping.scale = scale;
		shaping.state = state;

		const std::string& text = _text(pText);
		int len = int(text.size());

		// Where graphemes, words and lines may begin, for the whole text. Hidden markup
		// takes part, which may make a line break or word boundary more or less next to it.

		shaping.charFlags.assign( len, 0 );
		if( len > 0 )
		{
			std::vector<uint8_t> boundaries( len );

			Unicode::graphemeBoundaries( text, boundaries.data() );
			for( int i = 0 ; i < len ; i++ )
				if( boundaries[i] )
					shaping.charFlags[i] |= c_graphemeStart;

			Unicode::wordBoundaries( text, boundaries.data() );
			for( int i = 0 ; i < len ; i++ )
				if( boundaries[i] )
					shaping.charFlags[i] |= c_wordStart;

			auto pBreaks = reinterpret_cast<Unicode::LineBreak*>(boundaries.data());
			Unicode::lineBreaks( text, pBreaks );
			for( int i = 0 ; i < len ; i++ )
				if( pBreaks[i] != Unicode::LineBreak::None )
					shaping.charFlags[i] |= c_lineBreak;
		}

		TextAttr baseAttr;
		_baseStyle(pText)->exportAttr( state, &baseAttr, scale );

		std::vector<GlyphRun>	glyphRuns;

		auto addSegment = [&]( int begin, int end, int firstGlyph, int endGlyph, Font * pFont, const TextAttr& attr, const FontMetrics& metrics )
		{
			Segment seg;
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

		// Shapes text from begin to end, which has no control characters, as one segment per font.

		auto shapeRange = [&]( std::string_view shapeText, int begin, int end, int clusterBase, const TextAttr& attr, const FontMetrics& metrics )
		{
			if( end <= begin )
				return;

			ShapeSpec spec;
			spec.text = shapeText;
			spec.begin = begin;
			spec.end = end;
			spec.size = attr.size;

			glyphRuns.clear();
			int first = int(shaping.glyphs.size());
			attr.pFont->shapeWithFallback( spec, shaping.glyphs, glyphRuns );

			int nbRuns = int(glyphRuns.size());
			for( int i = 0 ; i < nbRuns ; i++ )
			{
				const GlyphRun& run = glyphRuns[i];
				if( run.end <= run.begin )
					continue;

				int segBegin = i == 0 ? begin : shaping.glyphs[run.begin].cluster;
				int segEnd = i + 1 < nbRuns ? shaping.glyphs[glyphRuns[i+1].begin].cluster : end;
				addSegment( segBegin + clusterBase, segEnd + clusterBase, run.begin, run.end, run.pFont, attr, metrics );
			}

			if( clusterBase != 0 )
			{
				for( int i = first ; i < int(shaping.glyphs.size()) ; i++ )
					shaping.glyphs[i].cluster += clusterBase;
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
					shapeRange( text, partBegin, i, 0, attr, metrics );

					if( text[i] == '\t' )
					{
						int glyph = int(shaping.glyphs.size());
						addSegment( i, i+1, glyph, glyph, nullptr, attr, metrics )->bTab = true;
					}
					partBegin = i + 1;
				}
			}
			shapeRange( text, partBegin, end, 0, attr, metrics );
		};

		// Go through the runs of the markup and the gaps between them, joining neighbours
		// with the same font and size.

		const auto& runs = pData->markup.runs;
		int nbRuns = int(runs.size());

		int			partBegin = 0;
		int			partEnd = 0;
		TextAttr	partAttr;

		int pos = 0;
		int runIdx = 0;

		while( pos < len )
		{
			const Run * pRun = (runIdx < nbRuns && runs[runIdx].begin <= pos) ? &runs[runIdx] : nullptr;
			int spanEnd = pRun ? std::min(pRun->end, len) : (runIdx < nbRuns ? runs[runIdx].begin : len);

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
				shapeRange( substitute, 0, int(substitute.size()), pRun->begin, attr, attr.pFont->metrics(attr.size) );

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

			if( partEnd > partBegin && (partEnd != pos || attr.pFont != partAttr.pFont || attr.size != partAttr.size) )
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

		spx ofsX = _charPosX(pText, charOfs);
		spx ofsY = _linePosY(pData, line, _size(pText).h ) + pData->lines[line].base;

		return CoordSPX(ofsX,ofsY);
	}

	//____ charRect() ________________________________________________________

	RectSPX FlowTextLayout::charRect( const TextItem * pText, int charOfs ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return RectSPX();

		const TextData * pData = _data(pText);
		const LineInfo * pLine = &pData->lines[line];

		spx width;
		spx lineX = _charDistance(pText, pLine->begin, charOfs, &width);
		spx xOfs = _linePosX( pLine, _size(pText).w ) + lineX;
		spx yOfs = _linePosY( pData, line, _size(pText).h );

		return RectSPX(xOfs,yOfs,width,pLine->height);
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

	//____ _charDistance() _____________________________________________________

	// Returns distance between beginning of line and beginning of character at charOfs,
	// and optionally the width of the cell of the character.

	spx FlowTextLayout::_charDistance( const TextItem * pText, int lineBegin, int charOfs, spx * pCellWidth ) const
	{
		const TextData *	pData = _data(pText);
		const std::string&	text = _text(pText);

		ClusterWalker walker( pData->shaping );
		walker.seek(lineBegin);

		spx distance = 0;
		if( pCellWidth )
			* pCellWidth = 0;

		while( walker.valid() && walker.begin <= charOfs )
		{
			const Segment& seg = * walker.pSegment;
			spx advance = seg.bTab ? _tabWidthSPX(seg.whitespaceAdvance, distance) : walker.advance;

			if( charOfs < walker.end )
			{
				int cells[c_maxClusterCells];
				int nbCells = seg.bSubstitute ? (cells[0] = walker.begin, 1) : _clusterCells( pData->shaping, walker.begin, walker.end, cells, c_maxClusterCells );

				int cell = 0;
				while( cell + 1 < nbCells && cells[cell+1] <= charOfs )
					cell++;

				spx cellWidth = advance / nbCells;
				distance += cellWidth * cell;

				if( pCellWidth )
					* pCellWidth = cell == nbCells - 1 ? advance - cellWidth * (nbCells - 1) : cellWidth;
				return distance;
			}

			distance += advance;
			walker.next();
		}

		return distance;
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
					_setTextDirty( m_pFocusedText, pCaret->dirtyRect(charRect(m_pFocusedText, caretOfs), _scale(m_pFocusedText)) );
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
		ClusterWalker	walker( pData->shaping );
		bool			bInSelection = false;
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

		std::vector<DecorationLine> decorationLines;

		int nbLines = int(pData->lines.size());
		for( int i = 0 ; i < nbLines ; i++ )
		{
			const LineInfo * pLine = &pData->lines[i];

			if( lineStart.y < clip.y + clip.h && lineStart.y + pLine->height > clip.y )
			{
				lineStart.x = canvas.x + _linePosX( pLine, canvas.w );

				bool bLineHasEllipsis = false;
				if( bNeedsEllipsis )
				{
					if( pLine->width > canvas.w )
						bLineHasEllipsis = true;
					else if( m_bLineWrap )
					{
						if( i+1 < nbLines && lineStart.y + pLine->spacing + pLine[1].height > clip.y + clip.h )
						{
							bLineHasEllipsis = true;

							// With lineWrap we readjust text for line that gets ellipsis since that might make it all fit.

							lineStart.x = std::max( canvas.x, canvas.x + _linePosX( pLine, canvas.w - ellipsisLength ));
						}
						else if( lineStart.y + pLine->spacing + pLine->height > clip.y + clip.h )
						{
							// Prevent partially displayed line from being displayed.
							// We might get here if previous line with ellipsis is skipped due to clipping.

							break;
						}
					}
				}

				spx		baseline = lineStart.y + pLine->base;
				spx		lineX = 0;							// Position relative to start of line.
				spx		ellipsisX = 0;

				decorationLines.clear();
				int lastDecorationLine[2] = { -1, -1 };		// Last underline and strikethrough segment, for merging.

				cursor.moveTo(pLine->begin);
				walker.seek(pLine->begin);

				for( ; walker.valid() && walker.begin < pLine->end && walker.begin < textLen ; walker.next() )
				{
					int charOfs = walker.begin;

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
						if (bInSelection)
							pDevice->setTintColor(baseTint * Color::blend(localTint, m_selectionCharColor, m_selectionCharBlend));
						else
							pDevice->setTintColor( baseTint * localTint );

						bRecalcColor = false;
					}

					const Segment& seg = * walker.pSegment;

					spx advance = seg.bTab ? _tabWidthSPX(seg.whitespaceAdvance, lineX) : walker.advance;
					spx x = lineX + advance;

					bool bWhitespace = seg.bTab || (!seg.bSubstitute && _isWhitespace(Utf8::codepointAt(text, charOfs)));

					if( !bWhitespace && advance > 0 )
					{
						if( bLineHasEllipsis && lineX + advance + ellipsisLength > canvas.w - (lineStart.x - canvas.x) )
							break;

						ellipsisX = x;
					}

					spx glyphX = lineStart.x + lineX;
					for( int g = walker.firstGlyph ; g < walker.endGlyph ; g++ )
					{
						const ShapedGlyph& glyph = glyphs[g];

						GlyphBitmap bitmap;
						if( seg.pFont->glyphBitmap(glyph.id, seg.size, bitmap) )
						{
							pDevice->setBlitSource(bitmap.pSurface);
							pDevice->blit( CoordSPX(glyphX + glyph.offsetX + bitmap.bearingX, baseline + glyph.offsetY + bitmap.bearingY), bitmap.rect );
						}
						glyphX += glyph.advance;
					}

					TextDecoration decoration = cursor.attr().decoration;

					if( decoration != TextDecoration::None && decoration != TextDecoration::Undefined && x > lineX )
					{
						const TextAttr& attr = cursor.attr();

						Color color = bInSelection ? Color::blend(localTint, m_selectionCharColor, m_selectionCharBlend) : localTint;
						spx thickness = std::max( spx(64), align(attr.size / 16) );

						const TextDecoration kinds[2] = { TextDecoration::Underline, TextDecoration::Strikethrough };

						for( int k = 0 ; k < 2 ; k++ )
						{
							if( (decoration & kinds[k]) == TextDecoration::None )
								continue;

							spx y;
							if( kinds[k] == TextDecoration::Underline )
								y = baseline + std::max( spx(64), align(attr.size / 10) );
							else
								y = baseline - align(attr.size * 3 / 10 + thickness / 2);		// Through middle of lowercase letters.

							int last = lastDecorationLine[k];
							if( last >= 0 && decorationLines[last].end == lineX && decorationLines[last].color == color && decorationLines[last].y == y )
								decorationLines[last].end = x;
							else
							{
								lastDecorationLine[k] = int(decorationLines.size());
								decorationLines.push_back( { lineX, x, y, thickness, color } );
							}
						}
					}

					lineX = x;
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

		// Render caret (if there is any)

		if( _caretVisible(pText) )
		{
			Caret * pCaret = _caret();
			if( pCaret )
				pCaret->render( pDevice, charRect(pText, _caretOfs(pText)) + canvas.pos(), scale );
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
		RectSPX area = rectForRange( pText, begChar, endChar - begChar );

		int begLine = charLine( pText, begChar );
		int endLine = charLine( pText, endChar );

		if( begLine < 0 || endLine < 0 )
			return;

		if( begLine == endLine )
		{
			pDevice->fill( area + canvas.pos(), color );
			return;
		}

		// Spanning multiple lines, fill each line separately.

		const TextData * pData = _data(pText);

		CoordSPX begPos = charPos( pText, begChar );
		CoordSPX endPos = charPos( pText, endChar );

		const LineInfo * pLine = &pData->lines[begLine];
		spx yPos = canvas.y + begPos.y - pLine->base;

		RectSPX fill;
		fill.x = canvas.x + begPos.x;
		fill.y = yPos;
		fill.w = pLine->width - (begPos.x - _linePosX( pLine, canvas.w));
		fill.h = pLine->height;
		pDevice->fill( fill, color );

		yPos += pLine->spacing;

		for( int line = begLine + 1 ; line < endLine ; line++ )
		{
			pLine = &pData->lines[line];

			fill.x = canvas.x + _linePosX( pLine, canvas.w);
			fill.y = yPos;
			fill.w = pLine->width;
			fill.h = pLine->height;
			pDevice->fill( fill, color );

			yPos += pLine->spacing;
		}

		pLine = &pData->lines[endLine];
		spx lineX = _linePosX( pLine, canvas.w);

		fill.x = canvas.x + lineX;
		fill.y = yPos;
		fill.w = endPos.x - lineX;
		fill.h = pLine->height;
		pDevice->fill( fill, color );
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
				_setTextDirty( pText, pCaret->dirtyRect( charRect(pText, newOfs), _scale(pText) ));

				if( oldOfs != newOfs )
					_setTextDirty( pText, pCaret->dirtyRect( charRect(pText, oldOfs), _scale(pText)) );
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
		_refresh(pText, true, true, true);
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
			defaultSize = _layoutLines( pText, pData, pData->shaping, -1, nullptr );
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
		bool bWrap = maxLineWidth >= 0;
		const std::string& text = _text(pText);
		int textLen = int(text.size());
		int scale = shaping.scale;

		if( pLines )
			pLines->clear();

		Cursor			cursor( this, pText, pData, scale, shaping.state );
		ClusterWalker	walker( shaping );

		SizeSPX	size;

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
			nextNewline = nl == std::string::npos ? textLen : int(nl);

			walker.seek(ofs);
		};

		auto finishLine = [&](int end, spx lineWidth, bool bHardBreak, bool bLastLine)
		{
			spx height = maxAscend + maxDescend;
			spx spacing = align( (maxAscend + maxDescendGap) * (bHardBreak ? m_hardLineSpacing : m_softLineSpacing) );

			if( pLines )
				pLines->push_back( { lineBegin, end, lineWidth, height, maxAscend, spacing, indent } );

			if( indent + lineWidth > size.w )
				size.w = indent + lineWidth;

			size.h += bLastLine ? height : spacing;
		};

		startLine(0, false);

		while( true )
		{
			int clusterBeg = walker.valid() ? walker.begin : textLen;

			// Handle hard line break

			if( nextNewline < textLen && nextNewline < clusterBeg )
			{
				finishLine( nextNewline + 1, width + eolCaretWidth, true, false );
				startLine( nextNewline + 1, false );
				continue;
			}

			// Handle end of text

			if( !walker.valid() )
			{
				finishLine( textLen + 1, width + eolCaretWidth, true, true );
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

			potentialWidth += advance;
			if( !bWhitespace && advance > 0 )
				width = potentialWidth;

			// Handle soft line break

			if( bWrap && width > maxLineWidth - indent - eolCaretWidth )
			{
				int lineEnd;

				if( breakpoint >= 0 )
				{
					lineEnd = breakpoint;
					width = bpWidth;
					maxAscend = bpMaxAscend;
					maxDescend = bpMaxDescend;
					maxDescendGap = bpMaxDescendGap;
				}
				else if( preGlyphWidth > 0 )
				{
					lineEnd = walker.begin;
					width = preGlyphWidth;
				}
				else
				{
					// Cluster wider than line, we have to keep it anyway. Trailing whitespace
					// takes no space so we keep that too instead of starting next line with it.

					lineEnd = walker.end;
					while( lineEnd < textLen && (text[lineEnd] == ' ' || text[lineEnd] == '\t') )
						lineEnd++;
				}

				// No soft break if line ends here anyway.

				if( lineEnd < textLen && text[lineEnd] != '\n' )
				{
					finishLine( lineEnd, width + eolCaretWidth, false, false );
					startLine( lineEnd, true );
					continue;
				}
			}

			walker.next();
		}

		return alignUp(size);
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
		int begChar = ofs;
		int endChar = ofs + length;

		const TextData * pData = _data(pText);
		SizeSPX canvas = _size(pText);

		int begLine = charLine(pText, begChar);
		int endLine = charLine(pText, endChar);

		if( begLine < 0 || endLine < 0 )
			return RectSPX();

		CoordSPX begPos = charPos(pText, begChar);
		CoordSPX endPos = charPos(pText, endChar);

		const LineInfo * pBegLine = &pData->lines[begLine];

		spx x1, x2, y1, y2;

		if (begLine == endLine)
		{
			x1 = begPos.x;
			y1 = begPos.y - pBegLine->base;
			x2 = endPos.x;
			y2 = y1 + pBegLine->height;
		}
		else
		{
			const LineInfo * pLine = pBegLine;

			spx yPos = begPos.y - pLine->base;

			x1 = begPos.x;
			y1 = yPos;
			x2 = pLine->width + _linePosX(pLine, canvas.w);

			yPos += pLine->spacing;

			for( int line = begLine + 1 ; line < endLine ; line++ )
			{
				pLine = &pData->lines[line];

				spx nx1 = _linePosX(pLine, canvas.w);
				spx nx2 = nx1 + pLine->width;

				if (nx1 < x1)
					x1 = nx1;
				if (nx2 > x2)
					x2 = nx2;

				yPos += pLine->spacing;
			}

			pLine = &pData->lines[endLine];

			spx nx1 = _linePosX(pLine, canvas.w);
			spx nx2 = endPos.x;

			if (nx1 < x1)
				x1 = nx1;
			if (nx2 > x2)
				x2 = nx2;

			y2 = yPos + pLine->height;
		}

		return RectSPX( x1, y1, x2-x1, y2-y1);
	}

	//____ rectForCaret() ______________________________________________________

	// Includes left/right margin where applicable.

	RectSPX FlowTextLayout::rectForCaret( const TextItem * pText ) const
	{
		Caret * pCaret = _caret();
		if( !_caretVisible(pText) || !pCaret )
			return RectSPX();

		return pCaret->dirtyRect( charRect(pText, _caretOfs(pText) ), _scale(pText) );
	}

	//____ rectForCaretWithMargin() ______________________________________________

	RectSPX FlowTextLayout::rectForCaretWithMargin( const TextItem * pText, int whitespacesBeforeAfter ) const
	{
		Caret * pCaret = _caret();
		if( !_caretVisible(pText) || !pCaret )
			return RectSPX();

		RectSPX cursorRect = pCaret->dirtyRect( charRect(pText, _caretOfs(pText) ), _scale(pText) );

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
		return Direction::Right;
	}

	//____ caretToPos() _____________________________________________________

	int FlowTextLayout::caretToPos( TextItem * pText, CoordSPX pos, spx& wantedLineOfs ) const
	{
		wantedLineOfs = -1;

		int line = _lineAtPosY(pText, pos.y, SelectMode::Closest );
		return  _charAtPosX(pText, line, pos.x, SelectMode::ClosestBegin );
	}

	//____ caretUp() ___________________________________________________________

	int FlowTextLayout::caretUp( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		int line = charLine(pText, charOfs );

		if( line > 0 )
		{
			if( wantedLineOfs == -1 )
				wantedLineOfs = _charPosX( pText, charOfs );

			charOfs = _charAtPosX(pText, line-1, wantedLineOfs, SelectMode::ClosestBegin );
		}
		return charOfs;
	}

	//____ caretDown() _________________________________________________________

	int FlowTextLayout::caretDown( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		int line = charLine(pText, charOfs );

		if( line >= 0 && line < int(_data(pText)->lines.size())-1 )
		{
			if( wantedLineOfs == -1 )
				wantedLineOfs = _charPosX( pText, charOfs );

			charOfs = _charAtPosX(pText, line+1, wantedLineOfs, SelectMode::ClosestBegin );
		}
		return charOfs;
	}

	//____ caretLeft() _________________________________________________________

	// Hidden runs take no space, so positions on both sides of them look the same.
	// We step over them so the caret always moves one visible character.

	int FlowTextLayout::caretLeft( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		const TextData * pData = _data(pText);

		charOfs = _skipHiddenBackward( pData, charOfs );
		if( charOfs > 0 )
		{
			charOfs = _skipHidden( pData, _prevGrapheme( pData, charOfs ), false );
			charOfs = _skipHiddenBackward( pData, charOfs );
		}

		wantedLineOfs = -1;
		return charOfs;
	}

	//____ caretRight() ________________________________________________________

	int FlowTextLayout::caretRight( TextItem * pText, int charOfs, spx& wantedLineOfs ) const
	{
		const TextData * pData = _data(pText);

		charOfs = _skipHiddenForward( pData, charOfs );
		if( charOfs < _length(pText) )
		{
			charOfs = _skipHidden( pData, _nextGrapheme( pData, charOfs ), true );
			charOfs = _skipHiddenForward( pData, charOfs );
		}

		wantedLineOfs = -1;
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
		switch( m_placement )
		{
			case Placement::NorthWest:
			case Placement::West:
			case Placement::SouthWest:
			default:
				return pLine->indent;
			case Placement::North:
			case Placement::Center:
			case Placement::South:
				return pLine->indent + Util::align((canvasWidth - pLine->indent - pLine->width) / 2);
			case Placement::NorthEast:
			case Placement::East:
			case Placement::SouthEast:
				return canvasWidth - pLine->width;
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
		switch( m_placement )
		{
			case Placement::NorthWest:
			case Placement::North:
			case Placement::NorthEast:
			default:
				return 0;
			case Placement::West:
			case Placement::Center:
			case Placement::East:
				return Util::align((canvasHeight - pData->textSize.h) / 2);
			case Placement::SouthWest:
			case Placement::South:
			case Placement::SouthEast:
				return canvasHeight - pData->textSize.h;
		}
	}

	//____ _charPosX() _________________________________________________________

	spx FlowTextLayout::_charPosX( const TextItem * pText, int charOfs ) const
	{
		int line = charLine(pText, charOfs);
		if( line < 0 )
			return 0;

		const LineInfo * pLine = &_data(pText)->lines[line];

		return _linePosX( pLine, _size(pText).w ) + _charDistance( pText, pLine->begin, charOfs );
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

	int FlowTextLayout::_charAtPosX( const TextItem * pText, int line, spx posX, SelectMode mode ) const
	{
		const TextData * pData = _data(pText);
		const std::string& text = _text(pText);
		int textLen = int(text.size());

		const LineInfo * pLine = &pData->lines[line];

		int lastCaretPos = _skipHidden( pData, _prevGrapheme( pData, pLine->end ), false );

		spx lineX = _linePosX( pLine, _size(pText).w );

		// Handle special case when we are left of line.

		if( posX < lineX )
		{
			if( mode == SelectMode::Marked )
				return -1;
			else
				return pLine->begin;
		}

		// Handle special case when we are right of line.

		if( posX >= lineX + pLine->width )
		{
			if( mode == SelectMode::Marked )
				return -1;
			else
				return lastCaretPos;
		}

		// We are somewhere inside the line, lets loop through the cells of its clusters.

		ClusterWalker walker( pData->shaping );
		walker.seek(pLine->begin);

		spx distance = lineX;

		while( walker.valid() && walker.begin < pLine->end && walker.begin < textLen )
		{
			const Segment& seg = * walker.pSegment;
			spx advance = seg.bTab ? _tabWidthSPX(seg.whitespaceAdvance, distance - lineX) : walker.advance;

			int cells[c_maxClusterCells];
			int nbCells = seg.bSubstitute ? (cells[0] = walker.begin, 1) : _clusterCells( pData->shaping, walker.begin, walker.end, cells, c_maxClusterCells );
			spx cellWidth = advance / nbCells;

			for( int cell = 0 ; cell < nbCells ; cell++ )
			{
				spx cellBeg = distance + cellWidth * cell;
				spx cellEnd = cell == nbCells - 1 ? distance + advance : cellBeg + cellWidth;
				int charOfs = cells[cell];

				// Check if we have passed our mark.

				if( cellEnd >= posX )
				{
					switch( mode )
					{
						case SelectMode::ClosestBegin:
						{
							if( posX - cellBeg <= cellEnd - posX )
								return charOfs;
							else
								return std::min( cell + 1 < nbCells ? cells[cell+1] : walker.end, lastCaretPos );
						}
						case SelectMode::ClosestEnd:
						{
							if( posX - cellBeg < cellEnd - posX )
								return _skipHidden( pData, _prevGrapheme(pData, charOfs), false );
							else
								return charOfs;
						}
						case SelectMode::Closest:
						case SelectMode::Marked:
						default:
							return charOfs;
					}
				}
			}

			distance += advance;
			walker.next();
		}

		return lastCaretPos;			// We have passed the end of the line, probably in lines cursor-margin.
	}

} // namespace wg
