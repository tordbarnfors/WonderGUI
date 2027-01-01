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
#ifndef	WAX_EDGEMAP_DOT_H
#define	WAX_EDGEMAP_DOT_H
#pragma once

#include <wax_object.h>
#include <wax_types.h>
#include <wax_geo.h>
#include <wax_color.h>
#include <wax_tint.h>

#include <vector>

namespace wax
{

	class Edgemap;
	typedef	StrongPtr<Edgemap>	Edgemap_p;
	typedef	WeakPtr<Edgemap>		Edgemap_wp;

	//____ Edgemap __________________________________________________________
	/**
	 * @brief A figure rasterized into rows of pixels, drawn by Device::drawEdgemap().
	 *
	 * An edgemap holds what a generator, such as EdgemapPolyline, has made of a figure: for
	 * each row of pixels the edges where the figure goes from one color to another, in order
	 * from the left. An edge has x where it enters the row at its top and x where it leaves it
	 * at its bottom, in spx from the left of the edgemap, and the color to its right: one of
	 * the colors of the edgemap, or none. Left of the first edge there is no color.
	 *
	 * Edges are straight through a row and go all the way through it. Where a figure begins or
	 * ends inside a row, or an edge turns in it, the row is divided into bands instead, each
	 * with a height in spx and edges of its own that go through the band. Bands are stacked
	 * from the top of their row in the order they are written, and their heights add up to at
	 * most 64, a whole row. What they leave, at the bottom, has no color, and where there is
	 * nothing above a band or between two there is a band without edges. Drawn as it is,
	 * what a row has of a color in a pixel is what its bands have, added up, wherever they
	 * are. Drawn through a Warpmap, where a pixel may be less or more than a row, they are
	 * where they are.
	 *
	 * So nothing in an edgemap overlaps: a pixel has a part of it in each color, and is
	 * blended once, with those parts together, see Device::drawEdgemap().
	 *
	 * The edges of a band are kept as three lists with an entry for each edge: where the edges
	 * are at the top of the band, where they are at its bottom, and the color right of each.
	 * A band only points at its lists, so bands share them: where edges go on from one band or
	 * row into the next, the bottom of the one is the top of the other, kept once. The bottom
	 * list of a band always comes right after its top list.
	 *
	 * How the content is laid out is the same for all edgemaps: a word for each row with its
	 * bands, the bands, and the lists they point at. An edgemap can guarantee more about its
	 * layout than that, which is its Layout, decided when it is created. What draws or reads
	 * an edgemap can take a shorter way with such a guarantee, and need not.
	 *
	 * - Layout::Complex guarantees nothing. It has bands and edges as the figure needs them,
	 *   up to maxBandEdges() edges in a band. Its content is written all at once, from the
	 *   top, with beginContent(), beginRow(), addBand(), addEdge() and endContent(). Lists are
	 *   shared where what is written allows it, and rows written one after another with the
	 *   same bands and edges are kept once, see sameRows(), so a figure with long vertical
	 *   stretches takes little room and time.
	 *
	 * - Layout::Simple has the same edges in every row, Blueprint::edges of them, each going
	 *   from the top of the edgemap to its bottom. It guarantees that row y has one band,
	 *   which is band y and a whole row, that the lists of positions are one after another
	 *   in the order of the rows, so that the bottom of each row is the top of the next, and
	 *   that all bands have the same list of colors. That makes its positions samples: one
	 *   for each edge at the top of each row and at the bottom of the last. They are set
	 *   with importSamples(), any edges of any samples at any time, and the color right of
	 *   each edge with setEdgeColor(). Its rows and bands never change.
	 *
	 * Rows are rows of pixels, each below the one before it, with Axis::X. With Axis::Y they are
	 * columns of pixels, each to the right of the one before it, and go from the top down: all
	 * that is said of rows here is then so with x and y having changed places, so that "left"
	 * is up and "below" is to the right. That is for figures with fewer edges across their
	 * columns than across their rows, as a line of text or a wave. It is how the content is
	 * laid out and nothing else: an edgemap looks the same when drawn, and its size, its Tints
	 * and the flip it is drawn with go by how it looks. contentSize() tells how long its rows are
	 * and how many.
	 *
	 * A color is a flat color or a Tint, a gradient placed over the rectangle of the edgemap
	 * as it is before it is turned or mirrored, so it follows the edgemap when it is. The
	 * tint of the device is applied on top of either, where the edgemap is drawn.
	 *
	 * The colors can be changed at any time, whatever the layout. Draws are rendered when the canvas
	 * update ends and read the edgemap then.
	 *
	 * An edgemap can be drawn turned and mirrored, see Device::flipDrawEdgemap().
	 *
	 * Edgemaps are made by the edgemap factory of the backend that is to draw them, see
	 * Backend::edgemapFactory(), which makes them of a class of its own built on this one,
	 * as SoftEdgemap. The content is in main memory whichever class it is. So far only the
	 * software backends have one.
	 */

	class Edgemap : public Object
	{
	public:

		//.____ Definitions _______________________________________________________

		// What an edgemap guarantees about how its content is laid out, see the class.

		enum class Layout
		{
			Complex,					// Nothing: bands and edges as written.
			Simple						// A band for each row with the same edges in all, their positions as samples that can be set.
		};

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			Axis			axis = Axis::X;				// Which way rows go, X or Y. See the class.
			int				colors = 1;					// Number of colors, 1 to maxColors().
			int				edges = 0;					// Layout::Simple only, mandatory there: edges in every row, 1 to maxBandEdges().
			Finalizer_p		finalizer = nullptr;
			Layout			layout = Layout::Complex;
			SizeI			size;						// Mandatory, pixels, as seen whatever the axis. Rows are at most maxWidth() long.
			bool			tiling = false;				// Layout::Simple only: its edges go on from its last row into its first, see nbSamples().
		};

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Geometry _________________________________________________

		SizeI	pixelSize() const { return m_size; }						// As seen, whatever the axis.
		Axis	axis() const { return m_axis; }							// Axis::X or Axis::Y.
		SizeI	contentSize() const { return m_contentSize; }			// Length of a row and number of rows: pixelSize(), with w and h changed places for Axis::Y.

		// For what draws the content: the flip that has it, as if its rows were rows of pixels in
		// an edgemap of contentSize(), come out as the edgemap does with the given flip.

		GfxFlip	contentFlip(GfxFlip flip) const;
		bool	isTiling() const { return m_bTiling; }

		static constexpr int	maxWidth() { return c_maxWidth; }
		static constexpr int	maxColors() { return c_maxColors; }

		//.____ Appearance _______________________________________________

		int				nbColors() const { return int(m_colors.size()); }
		const Color*	colors() const { return m_colors.data(); }

		bool			setColors(int begin, int end, const Color* pColors);
		bool			setColor(int index, Color color) { return setColors(index, index + 1, &color); }

		// A color is flat, as set by setColors(), or a Tint, as set by setTints(), whichever
		// was set last. A null among the tints leaves that color as it is.

		bool			setTints(int begin, int end, const Tint_p* pTints);
		bool			setTint(int index, Tint* pTint) { Tint_p p = pTint; return setTints(index, index + 1, &p); }

		const Tint_p*	tints() const { return m_tints.data(); }				// For each color, null if it is flat.
		bool			hasTints() const { return m_nbTints > 0; }

		//.____ Content __________________________________________________

		static constexpr int	c_fullHeight = 64;			// Height of a band that is a whole row.

		Layout	layout() const { return m_layout; }

		// Writing with Layout::Complex. Rows come in order from the top, the bands of a row and
		// the edges of a band in the order they are added. Rows not begun when the content ends
		// are empty. Edges of a band are to be in order from the left, at its top and at its
		// bottom alike. color is right of the edge: 0 for none, otherwise 1 + index of color.
		// A band has a height of 1 to c_fullHeight, one without height is left out, as are bands
		// beyond 255 in a row. These do nothing with another layout.
		//
		// There is a limit to what can be kept: maxBandEdges() edges in a band,
		// maxColorEntries() entries in the lists of colors, which are shared by bands after
		// each other with the same colors in the same order, and maxKeptBands() bands in all,
		// not counting those of rows that are the same as the row before. Content beyond any
		// of them is too complex: endContent() then reports an error, leaves the edgemap
		// empty and returns false.

		void	beginContent();
		void	beginRow();
		void	addBand(int height);
		void	addEdge(spx xTop, spx xBottom, int color);
		bool	endContent();

		static constexpr int	maxBandEdges() { return c_maxBandEdges; }
		static constexpr int	maxColorEntries() { return c_maxColorEntries; }
		static constexpr int	maxKeptBands() { return c_maxKeptBands; }

		// Writing with Layout::Simple. Each of its rowEdges() edges has nbSamples() samples:
		// sample y is where the edge is at the top of row y, the last one where it is at the
		// bottom of the last row, in spx from the left. Until imported all edges are at the
		// right side, which is an empty edgemap.
		//
		// One made with Blueprint::tiling is for Device::tileEdgemap(): it has a sample for
		// each row and no more, and its edges go from the last sample back to the first
		// through its last row, so that copies of it below each other fit together.
		//
		// importSamples() takes samples sampleBegin up to sampleEnd of edges edgeBegin up to
		// edgeEnd. pSource points at the first of them, sample sampleBegin of edge edgeBegin.
		// samplePitch is the step in the source between samples of an edge (1 if 0) and
		// edgePitch between edges (samplePitch times the number of samples if 0, which is all
		// of an edge before the next). Float samples are fractions of the width.
		//
		// A sample may be outside the edgemap, left of it or right of it, as an edge may
		// leave it between two samples: what is outside is not drawn. They are kept within
		// maxSamplePosition() of its left side.
		//
		// Edges are kept in order from the left, at every sample. Among those imported
		// together an edge left of the one before it is moved to it. The
		// other edges give way to those imported: one before them that is further right is
		// moved left to the first of them, one after them that is further left is moved right
		// to the last. So edges that are in order when all are imported end up as given,
		// in whatever order and portions they come.
		//
		// exportBounds() gives, for each of nSections sections of sectionWidth rows, the least
		// position of edge firstEdge and the greatest of edge lastEdge among the samples of the
		// section, as two values after each other, those of each section minMaxPitch values
		// after those of the section before. The first section begins mapOffset rows before
		// the edgemap, which may be negative. Sections with no samples get INT_MAX and
		// INT_MIN.
		//
		// Edge i has color i + 1 right of it to begin with, none if there is no such color.
		// These return false, and exportBounds() does nothing, with another layout.

		int			rowEdges() const { return m_simpleEdges; }							// 0 unless Layout::Simple.
		int			nbSamples() const { return m_layout != Layout::Simple ? 0 : m_bTiling ? m_contentSize.h : m_contentSize.h + 1; }

		static constexpr spx	maxSamplePosition() { return c_maxSamplePosition; }

		bool		importSamples(const spx* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch = 0, int samplePitch = 0);
		bool		importSamples(const float* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch = 0, int samplePitch = 0);

		const spx*	samples(int sample) const { return m_positions.data() + sample * m_simpleEdges; }	// The edges at a sample, from the left.

		void		exportBounds(spx* pMinMaxOutput, int nSections, int sectionWidth, int firstEdge, int lastEdge, int mapOffset = 0, int minMaxPitch = 2) const;

		bool		setEdgeColor(int edge, int color);

		// How many of the edges of each band that are drawn, from the left: a band with more
		// has only its first renderEdges() drawn, and the color right of the last of those
		// goes on to the right side. So an edgemap, most often one with Layout::Simple, can
		// be made with room for many edges and have as many of them drawn as are needed at
		// the time, without being made anew and without the others being gone through.
		// All of them to begin with.

		bool	setRenderEdges(int nEdges);
		int		renderEdges() const { return m_renderEdges; }

		// Reading, the same whatever the layout: row y has rowBands(y) bands, each with its
		// height and three lists of nEdges entries. nEdges is what is to be drawn, at most
		// renderEdges().

		struct Band
		{
			int					height;				// 1 to c_fullHeight.
			int					nEdges;
			const spx*			pTop;				// Where the edges are at the top of the band, from the left of the edgemap...
			const spx*			pBottom;			// ...and at its bottom.
			const uint8_t*		pColors;			// Right of each edge: 0 for none, otherwise 1 + index of color.
		};

		inline int		rowBands(int y) const;
		inline Band		band(int y, int index) const;

		// Number of rows from y on that are the same as row y, itself included. Rows written
		// one after another with the same bands and edges are kept once, which this tells
		// without comparing them, so that they can be drawn together. Always 1 with
		// Layout::Simple, where each row has a band of its own.

		inline int		sameRows(int y) const;

		// The content as it is kept, for sending all of it somewhere at once: to an edgemap
		// in another process, through a stream or into a file. It is the lists the bands point
		// into and the bands and rows themselves, see the class:
		//
		// - pRows has a word for each row: which its first band is (upper 24 bits) and how many
		//   it has (low 8). An empty row is 0, rows that are the same have the same word.
		// - pBands has two words for each band: where its top list is in pPositions, its
		//   bottom list coming right after, and one with where its colors are in pEdgeColors
		//   (low 18 bits), its number of edges (8 bits) and its height - 1 (top 6 bits).
		// - pPositions are in spx from the left, pEdgeColors what is right of each edge: 0 for
		//   none, otherwise 1 + index of color.
		//
		// content() is valid until the content is next written. importContent() takes that of
		// an edgemap of the same size, for one with Layout::Complex: it is checked, so that
		// nothing points outside the lists and nothing is beyond what an edgemap can keep,
		// and positions are kept within the edgemap. If it does not hold, an error is
		// reported, the edgemap is left empty and false returned. The lists are copied.

		struct Content
		{
			const uint32_t*	pRows = nullptr;
			int				nRows = 0;
			const uint32_t*	pBands = nullptr;
			int				nBands = 0;
			const spx*		pPositions = nullptr;
			int				nPositions = 0;
			const uint8_t*	pEdgeColors = nullptr;
			int				nEdgeColors = 0;
		};

		Content	content() const;
		bool	importContent(const Content& content);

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

		Edgemap(const Blueprint& bp);
		virtual ~Edgemap() {}

		// For the classes built on this one: if a blueprint can be made an edgemap of, with
		// an error reported if not, and what is called when colors begin up to end have been
		// set, to a color or to a Tint.

		static bool		_validateBlueprint(const Blueprint& blueprint);

		virtual void	_colorsUpdated(int begin, int end) {}

		// And what is called when the content has been written anew (Layout::Complex), when
		// samples sampleBegin up to sampleEnd have been imported, where any edge of those
		// samples may have moved (Layout::Simple), and when the color right of an edge has
		// been set, or how many edges are drawn.

		virtual void	_contentUpdated() {}
		virtual void	_samplesUpdated(int sampleBegin, int sampleEnd) {}
		virtual void	_edgeColorsUpdated() {}
		virtual void	_renderEdgesUpdated() {}

		// A band, 8 bytes: where its top list is in m_positions, with its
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

		template<typename T>
		bool		_importSamples(const T* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch, int samplePitch);
		bool		_sameBand(const BandData& a, const BandData& b) const;

		static constexpr int	c_maxWidth = 16383;
		static constexpr int	c_maxColors = 255;
		static constexpr int	c_maxRowBands = 255;
		static constexpr int	c_maxBandEdges = 255;
		static constexpr int	c_maxColorEntries = 1 << 18;
		static constexpr int	c_maxKeptBands = 1 << 24;
		static constexpr spx	c_maxSamplePosition = 1 << 26;		// A million pixels. Kernels have positions in 24.8 and add two up.

		SizeI					m_size;						// As seen.
		SizeI					m_contentSize;				// Length of a row and number of rows.
		Axis					m_axis = Axis::X;
		std::vector<Color>		m_colors;
		std::vector<Tint_p>		m_tints;					// For each color, null if it is flat.
		int						m_nbTints = 0;

		Layout					m_layout = Layout::Complex;
		int						m_renderEdges = c_maxBandEdges;
		bool					m_bTiling = false;			// Layout::Simple: the samples at the bottom of the last row are a copy of the first.
		int						m_simpleEdges = 0;			// Edges of each row with Layout::Simple, otherwise 0.

		// Lists of positions and of colors, which the bands point at.

		std::vector<spx>		m_positions;
		std::vector<uint8_t>	m_edgeColors;

		// The bands, those of a row together, and for each row a word with how many bands it
		// has (low 8 bits) and which its first one is (the other 24). An empty row is 0, and
		// rows that are the same have the same word.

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

	inline int Edgemap::rowBands(int y) const
	{
		return int(m_rows[y] & 0xFF);
	}

	//____ band() _____________________________________________________________

	inline Edgemap::Band Edgemap::band(int y, int index) const
	{
		const BandData& data = m_bands[(m_rows[y] >> 8) + index];
		const int nEdges = data.nEdges();
		const spx* pTop = m_positions.data() + data.top;

		return { data.height(), nEdges < m_renderEdges ? nEdges : m_renderEdges, pTop, pTop + nEdges, m_edgeColors.data() + data.colors() };
	}

	//____ sameRows() _________________________________________________________

	inline int Edgemap::sameRows(int y) const
	{
		const uint32_t row = m_rows[y];
		int end = y + 1;

		while (end < m_contentSize.h && m_rows[end] == row)
			end++;

		return end - y;
	}
}

#endif //WAX_EDGEMAP_DOT_H
