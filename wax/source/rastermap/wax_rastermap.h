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
#ifndef	WAX_RASTERMAP_DOT_H
#define	WAX_RASTERMAP_DOT_H
#pragma once

#include <wax_object.h>
#include <wax_types.h>
#include <wax_geo.h>
#include <wax_color.h>

#include <vector>

namespace wax
{

	class Rastermap;
	typedef	StrongPtr<Rastermap>	Rastermap_p;
	typedef	WeakPtr<Rastermap>		Rastermap_wp;

	//____ Rastermap __________________________________________________________
	/**
	 * @brief A figure rasterized into rows of pixels, drawn by Device::drawRastermap().
	 *
	 * A rastermap holds what a generator, such as RastermapPolyline, has made of a figure: for
	 * each row of pixels the edges where the figure goes from one color to another, in order
	 * from the left. An edge has x where it enters the row at its top and x where it leaves it
	 * at its bottom, in spx from the left of the rastermap, and the color to its right: one of
	 * the colors of the rastermap, or none. Left of the first edge there is no color.
	 *
	 * Edges are straight through a row and go all the way through it. Where a figure begins or
	 * ends inside a row, or an edge turns in it, the row is divided into bands instead, each
	 * with a height in spx and edges of its own that go through the band. Bands have no place
	 * in the row, only a height: what a row has of a color in a pixel is what its bands have,
	 * added up. The heights of the bands of a row add up to at most 64, a whole row. What
	 * they leave has no color.
	 *
	 * So nothing in a rastermap overlaps: a pixel has a part of it in each color, and is
	 * blended once, with those parts together, see Device::drawRastermap().
	 *
	 * The edges of a band are kept as three lists with an entry for each edge: where the edges
	 * are at the top of the band, where they are at its bottom, and the color right of each.
	 * A band only points at its lists, so bands share them: where edges go on from one band or
	 * row into the next, the bottom of the one is the top of the other, kept once. The bottom
	 * list of a band always comes right after its top list.
	 *
	 * There are two kinds, decided when the rastermap is created:
	 *
	 * - A complex rastermap (Blueprint::edges is 0) has bands and edges as the figure needs
	 *   them, up to maxBandEdges() edges in a band. Its content is written all at once, from
	 *   the top, with beginContent(), beginRow(), addBand(), addEdge() and endContent(). Lists
	 *   are shared where what is written allows it, and rows written one after another with
	 *   the same bands and edges are kept once, see sameRows(), so a figure with long vertical
	 *   stretches takes little room and time.
	 *
	 * - A simple rastermap (Blueprint::edges is the number of them) has the same edges in
	 *   every row, each going from the top of the rastermap to its bottom, and whole rows
	 *   only. Its content is a sample for each edge at the top of each row and one at the
	 *   bottom of the last, where the edge is there, so the bottom of each row is the top of
	 *   the next. Samples are set with setSamples(), any of them at any time, and the color
	 *   right of each edge with setEdgeColor().
	 *
	 * The colors can be changed at any time, for both kinds. Draws are rendered when the canvas
	 * update ends and read the rastermap then.
	 *
	 * A rastermap can be drawn turned and mirrored, see Device::flipDrawRastermap().
	 *
	 * This is a first version for the software backends, which keeps its content in main
	 * memory.
	 */

	class Rastermap : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			int				colors = 1;					// Number of colors, 1 to maxColors().
			int				edges = 0;					// Makes a simple rastermap with this many edges in every row. 0 makes a complex one.
			Finalizer_p		finalizer = nullptr;
			SizeI			size;						// Mandatory, pixels. At most maxWidth() wide.
		};

		//.____ Creation __________________________________________________________

		static Rastermap_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Geometry _________________________________________________

		SizeI	pixelSize() const { return m_size; }

		static constexpr int	maxWidth() { return c_maxWidth; }
		static constexpr int	maxColors() { return c_maxColors; }

		//.____ Appearance _______________________________________________

		int				nbColors() const { return int(m_colors.size()); }
		const Color*	colors() const { return m_colors.data(); }

		bool			setColors(int begin, int end, const Color* pColors);
		bool			setColor(int index, Color color) { return setColors(index, index + 1, &color); }

		//.____ Content __________________________________________________

		static constexpr int	c_fullHeight = 64;			// Height of a band that is a whole row.

		bool	isSimple() const { return m_simpleEdges > 0; }

		// Writing a complex rastermap. Rows come in order from the top, the bands of a row and
		// the edges of a band in the order they are added. Rows not begun when the content ends
		// are empty. Edges of a band are to be in order from the left, at its top and at its
		// bottom alike. color is right of the edge: 0 for none, otherwise 1 + index of color.
		// A band has a height of 1 to c_fullHeight, one without height is left out, as are bands
		// beyond 255 in a row. These do nothing for a simple rastermap.
		//
		// There is a limit to what can be kept: maxBandEdges() edges in a band,
		// maxColorEntries() entries in the lists of colors, which are shared by bands after
		// each other with the same colors in the same order, and maxKeptBands() bands in all,
		// not counting those of rows that are the same as the row before. Content beyond any
		// of them is too complex: endContent() then reports an error, leaves the rastermap
		// empty and returns false.

		void	beginContent();
		void	beginRow();
		void	addBand(int height);
		void	addEdge(spx xTop, spx xBottom, int color);
		bool	endContent();

		static constexpr int	maxBandEdges() { return c_maxBandEdges; }
		static constexpr int	maxColorEntries() { return c_maxColorEntries; }
		static constexpr int	maxKeptBands() { return c_maxKeptBands; }

		// Writing a simple rastermap. It has pixelSize().h + 1 samples: sample y is where its
		// edges are at the top of row y, the last one where they are at the bottom of the last
		// row. setSamples() takes rowEdges() positions for each of samples sampleBegin up to
		// sampleEnd, from the left. They are kept within the rastermap and in order: an edge
		// left of the one before it is moved to it. Until set all edges are at the right side,
		// which is an empty rastermap.
		//
		// Edge i has color i + 1 right of it to begin with, none if there is no such color.
		// These return false for a complex rastermap.

		int			rowEdges() const { return m_simpleEdges; }

		bool		setSamples(int sampleBegin, int sampleEnd, const spx* pPositions);
		const spx*	samples(int sample) const { return m_positions.data() + sample * m_simpleEdges; }

		bool		setEdgeColor(int edge, int color);

		// Reading, the same for both kinds: row y has rowBands(y) bands, each with its height
		// and three lists of nEdges entries.

		struct Band
		{
			int					height;				// 1 to c_fullHeight.
			int					nEdges;
			const spx*			pTop;				// Where the edges are at the top of the band, from the left of the rastermap...
			const spx*			pBottom;			// ...and at its bottom, which is pTop + nEdges.
			const uint8_t*		pColors;			// Right of each edge: 0 for none, otherwise 1 + index of color.
		};

		inline int		rowBands(int y) const;
		inline Band		band(int y, int index) const;

		// Number of rows from y on that are the same as row y, itself included. Rows of a
		// complex rastermap written one after another with the same bands and edges are kept
		// once, which this tells without comparing them, so that they can be drawn together.
		// Always 1 for a simple rastermap.

		inline int		sameRows(int y) const;

		// What the content takes and has. Bands and edges are counted as written, positions
		// and color entries as kept: an edge has two positions and a color, less where lists
		// are shared.

		int		contentBytes() const;
		int		nbBands() const { return m_nbBands; }
		int		nbEdges() const { return m_nbEdges; }
		int		nbPositions() const { return int(m_positions.size()); }
		int		nbColorEntries() const { return int(m_edgeColors.size()); }
		int		maxBands() const { return m_maxBands; }			// Most bands in a row.
		int		maxEdges() const { return m_maxEdges; }			// Most edges in a band.

	protected:

		Rastermap(const Blueprint& bp);
		virtual ~Rastermap() {}

		// A band of a complex rastermap, 8 bytes: where its top list is in m_positions, with its
		// bottom list right after, and in one word where its colors are in m_edgeColors (18
		// bits), its number of edges (8 bits) and its height - 1 (6 bits).

		struct BandData
		{
			uint32_t	top;
			uint32_t	packed;

			int			colors() const { return int(packed & 0x3FFFF); }
			int			nEdges() const { return int((packed >> 18) & 0xFF); }
			int			height() const { return int(packed >> 26) + 1; }
		};

		void		_endBand();
		void		_endRow();
		bool		_sameBand(const BandData& a, const BandData& b) const;

		static constexpr int	c_maxWidth = 16383;
		static constexpr int	c_maxColors = 255;
		static constexpr int	c_maxRowBands = 255;
		static constexpr int	c_maxBandEdges = 255;
		static constexpr int	c_maxColorEntries = 1 << 18;
		static constexpr int	c_maxKeptBands = 1 << 24;

		SizeI					m_size;
		std::vector<Color>		m_colors;

		int						m_simpleEdges = 0;			// Edges of each row of a simple rastermap, 0 if it is complex.

		// Lists. A simple rastermap has its samples in m_positions, the edges of sample 0 first,
		// and one list of colors. A complex one has what its bands point at.

		std::vector<spx>		m_positions;
		std::vector<uint8_t>	m_edgeColors;

		// Complex only: the bands, those of a row together, and for each row a word with how
		// many bands it has (low 8 bits) and which its first one is (the other 24). An empty
		// row is 0, and rows that are the same have the same word.

		std::vector<BandData>	m_bands;
		std::vector<uint32_t>	m_rows;

		// The row and the band being written.

		int						m_row = 0;					// -1 before the first, the height when the content is ended.
		bool					m_bRowOpen = false;
		bool					m_bBandOpen = false;
		bool					m_bTooComplex = false;		// More edges in a band or more entries of color than can be kept.
		int						m_bandHeight = 0;
		std::vector<spx>		m_bandTop;
		std::vector<spx>		m_bandBottom;
		std::vector<uint8_t>	m_bandColors;

		size_t					m_rowBandsStart = 0;		// Sizes when the row was begun, to take it back if it is the same as the one before.
		size_t					m_rowPositionsStart = 0;
		size_t					m_rowColorsStart = 0;
		int						m_prevRow = -1;				// Latest row with bands, -1 if the row before this one has none.

		int		m_nbBands = 0;
		int		m_nbEdges = 0;
		int		m_maxBands = 0;
		int		m_maxEdges = 0;
	};

	//____ rowBands() _________________________________________________________

	inline int Rastermap::rowBands(int y) const
	{
		return m_simpleEdges > 0 ? 1 : int(m_rows[y] & 0xFF);
	}

	//____ band() _____________________________________________________________

	inline Rastermap::Band Rastermap::band(int y, int index) const
	{
		if (m_simpleEdges > 0)
		{
			const spx* pTop = m_positions.data() + y * m_simpleEdges;
			return { c_fullHeight, m_simpleEdges, pTop, pTop + m_simpleEdges, m_edgeColors.data() };
		}

		const BandData& data = m_bands[(m_rows[y] >> 8) + index];
		const int nEdges = data.nEdges();
		const spx* pTop = m_positions.data() + data.top;

		return { data.height(), nEdges, pTop, pTop + nEdges, m_edgeColors.data() + data.colors() };
	}

	//____ sameRows() _________________________________________________________

	inline int Rastermap::sameRows(int y) const
	{
		if (m_simpleEdges > 0)
			return 1;

		const uint32_t row = m_rows[y];
		int end = y + 1;

		while (end < m_size.h && m_rows[end] == row)
			end++;

		return end - y;
	}
}

#endif //WAX_RASTERMAP_DOT_H
