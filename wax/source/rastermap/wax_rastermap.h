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
	 * The colors can be changed at any time, without the rows. The rows are written all at
	 * once, from the top, with beginContent(), beginRow(), addBand(), addEdge() and
	 * endContent(). Draws are rendered when the canvas update ends and read the rastermap
	 * then.
	 *
	 * Rows written one after another with the same bands and edges are kept once, see
	 * sameRows(), so a figure with long vertical stretches takes little room and time.
	 *
	 * A rastermap can be drawn turned and mirrored, see Device::flipDrawRastermap().
	 *
	 * This is a first version for the software backends, which keeps its rows in main memory.
	 */

	class Rastermap : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			int				colors = 1;					// Number of colors, 1 to maxColors().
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

		struct Edge
		{
			spx		xTop;				// From the left of the rastermap, 0 to its width.
			spx		xBottom;
			int		color;				// Right of the edge: 0 for none, otherwise 1 + index of color.
		};

		// Writing. Rows come in order from the top, the bands of a row and the edges of a band
		// in the order they are added. Rows not begun when the content ends are empty. Edges
		// of a band are to be in order from the left, at its top and at its bottom alike.

		void	beginContent();
		void	beginRow();
		void	addBand(int height);
		void	addEdge(spx xTop, spx xBottom, int color);
		void	endContent();

		// Reading. A row is 16-bit words: the number of bands, then for each band its height,
		// its number of edges and its edges, three words each, see readEdge().

		const uint16_t*		row(int y) const { return m_data.data() + m_rowOffsets[y]; }

		// Number of rows from y on that are the same as row y, itself included. Rows written
		// one after another with the same bands and edges are kept once, which this tells
		// without comparing them, so that they can be drawn together.

		inline int			sameRows(int y) const;

		static inline Edge	readEdge(const uint16_t*& pWords);

		// What the content takes and has.

		int		contentBytes() const { return int(m_data.size() * sizeof(uint16_t) + m_rowOffsets.size() * sizeof(uint32_t)); }
		int		nbBands() const { return m_nbBands; }
		int		nbEdges() const { return m_nbEdges; }
		int		maxBands() const { return m_maxBands; }			// Most bands in a row.
		int		maxEdges() const { return m_maxEdges; }			// Most edges in a band.

	protected:

		Rastermap(const Blueprint& bp);
		virtual ~Rastermap() {}

		void	_endRow();

		static constexpr int	c_maxWidth = 16383;			// 20 bits of spx.
		static constexpr int	c_maxColors = 255;

		SizeI					m_size;
		std::vector<Color>		m_colors;

		std::vector<uint32_t>	m_rowOffsets;				// Of each row into m_data.
		std::vector<uint16_t>	m_data;						// Starts with a row without bands, which all empty rows are.

		int		m_row = 0;						// Row being written, -1 before the first.
		int		m_rowStart = 0;					// Where it starts in m_data...
		int		m_bandStart = -1;				// ...and its latest band, -1 if none.
		int		m_prevStart = 0;				// Where the row before it starts, 0 if it is empty.

		int		m_nbBands = 0;
		int		m_nbEdges = 0;
		int		m_maxBands = 0;
		int		m_maxEdges = 0;
	};

	//____ sameRows() _________________________________________________________

	inline int Rastermap::sameRows(int y) const
	{
		const uint32_t offset = m_rowOffsets[y];
		int end = y + 1;

		while (end < m_size.h && m_rowOffsets[end] == offset)
			end++;

		return end - y;
	}

	//____ readEdge() _________________________________________________________
	// Positions are 20 bits each: their low 16 bits in the first two words, their high 4 bits
	// in the low byte of the third, which has the color in its high byte.

	inline Rastermap::Edge Rastermap::readEdge(const uint16_t*& pWords)
	{
		Edge edge;
		edge.xTop = pWords[0] | (spx(pWords[2] & 0xF) << 16);
		edge.xBottom = pWords[1] | (spx(pWords[2] & 0xF0) << 12);
		edge.color = pWords[2] >> 8;
		pWords += 3;
		return edge;
	}
}

#endif //WAX_RASTERMAP_DOT_H
