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
#ifndef WAX_GPUEDGEMAP_DOT_H
#define WAX_GPUEDGEMAP_DOT_H
#pragma once

#include <wax_edgemap.h>

#include <vector>

namespace wax
{

	class GpuEdgemap;
	typedef StrongPtr<GpuEdgemap> GpuEdgemap_p;
	typedef WeakPtr<GpuEdgemap> GpuEdgemap_wp;

	//____ GpuEdgemap _______________________________________________________
	/**
	 * @brief Base class of the edgemaps of GpuBackends.
	 *
	 * Everything the edgemap shader reads of an edgemap is in one buffer of float4
	 * entries, which this class fills in from what Edgemap has in main memory. Subclasses
	 * only create the buffer, see _allocBuffer().
	 *
	 *   Header, one entry: where the color indexes, the flat colors and the tint table are,
	 *   and how far after its strip the positions of an edge are.
	 *   Rows, one each: where the bands of the row are and how many, where its skip tables are,
	 *   0 for none, and how many cells they have.
	 *   Bands, one each: where its edge strips are, its number of edges, its height as a part
	 *   of a row, and where the colors of its edges are among the color indexes.
	 *   Edge strips, one for each edge of each band: where the edge begins in pixels along the
	 *   row, how much coverage it gains for each pixel, and what the first and the last pixel
	 *   it passes through add. Worked out from where the edge is at the top and at the bottom
	 *   of its band. They are not shared
	 *   between bands as the lists of positions are, each being made from two of those.
	 *   Positions, one for each edge of each band, as far after the strips as there are strips:
	 *   where the edge is at the top and at the bottom of its band, in pixels, for warps.
	 *   Color indexes, four to an entry: the color right of each edge, as Edgemap has them.
	 *   Flat colors, one for each color and one first for none.
	 *   Tint table, one for each: x is the offset of the tint block of the color, -1 for a
	 *   flat color.
	 *   Tint blocks, a slot for each color that has a Tint.
	 *   Skip tables, for rows with more than c_maxUnskippedEdges edges in a band: for each
	 *   band of the row and each cell of c_skipCell pixels along it the first edge that is not
	 *   all to the left of the cell, four to an entry. So the shader only goes through the edges
	 *   at a pixel and not all those before it. Rows kept once have their tables once.
	 *
	 * A new buffer is made when the content is written anew or the colors that have a Tint
	 * are not those that had. Samples imported, colors and the colors of edges are written
	 * into the buffer there is.
	 */

	class GpuEdgemap : public Edgemap
	{
		friend class GpuBackend;

	public:

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo   TYPEINFO;

	protected:

		GpuEdgemap(const Blueprint& bp);
		~GpuEdgemap();

		// Subclasses call this when constructed, and when they have got a new buffer for the
		// content they had, for example on a new device. Returns false if there is no buffer.

		bool	_createContent();

		// Creates a buffer of the given size, mapped for writing, without letting go of the one
		// we have, which the GPU may read while the new one is filled in. Returns null on
		// failure. It is only written to, so it can be in memory that is slow to read.

		virtual float *	_allocBuffer( size_t bytes ) = 0;

		// Lets go of the buffer we had, for the one _allocBuffer() made. It may still be in use
		// by the GPU, which the subclass has to wait for or keep it around until it isn't.

		virtual void	_commitBuffer() = 0;

		void	_contentUpdated() override;
		void	_samplesUpdated(int sampleBegin, int sampleEnd) override;
		void	_edgeColorsUpdated() override;
		void	_colorsUpdated(int begin, int end) override;

		bool	_rebuild();
		void	_writeStrips(float* pOut, const spx* pTop, const spx* pBottom, int nEdges);
		void	_writeColorIndexes();
		void	_writeColors(int begin, int end);

		static const int c_skipCell = 32;				// Pixels, as ps_edgemap.hlsl has it.
		static const int c_maxUnskippedEdges = 4;

		static int	_skipEntries(int nBands, int nCells) { return (nBands * nCells + 3) / 4; }
		int		_skipCells() const { return (m_contentSize.w + c_skipCell - 1) / c_skipCell; }
		void	_writeSkipTables(float* pOut, int row) const;

		static const int c_tintSlotSize;		// In float4 entries.

		float *	m_pGpuData = nullptr;			// Mapped content of the buffer, null if there is none. Written to, never read.

		// Where things are in the buffer, in float4 entries. The rows are right after the header.

		int		m_bandsOfs = 0;
		int		m_stripsOfs = 0;
		int		m_positionsDelta = 0;			// From the strip of an edge to its positions.
		int		m_colorIndexOfs = 0;
		int		m_flatColorsOfs = 0;
		int		m_tintTableOfs = 0;
		int		m_tintSlotsOfs = 0;
		int		m_skipOfs = 0;					// 0 if there are none.

		std::vector<int16_t>	m_tintSlots;	// Which slot each color has in the buffer there is, -1 for none.
	};

} // namespace wax
#endif // WAX_GPUEDGEMAP_DOT_H
