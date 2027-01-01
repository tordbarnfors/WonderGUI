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
#include <wax_gpuedgemap.h>
#include <wax_tinttools.h>

#include <algorithm>
#include <cstring>

namespace wax
{

	const TypeInfo GpuEdgemap::TYPEINFO = { "GpuEdgemap", &Edgemap::TYPEINFO };

	const int GpuEdgemap::c_tintSlotSize = TintTools::gpuTintBlockMaxSize(Tint::c_maxMixComponents, Tint::c_maxMixComponents * Tint::c_maxStops);

	//____ constructor ___________________________________________________________

	GpuEdgemap::GpuEdgemap(const Blueprint& bp) : Edgemap(bp)
	{
	}

	//____ destructor ____________________________________________________________

	GpuEdgemap::~GpuEdgemap()
	{
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& GpuEdgemap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _createContent() ______________________________________________________

	bool GpuEdgemap::_createContent()
	{
		m_pGpuData = nullptr;
		return _rebuild();
	}

	//____ _contentUpdated() _____________________________________________________

	void GpuEdgemap::_contentUpdated()
	{
		if (m_pGpuData)
			_rebuild();
	}

	//____ _samplesUpdated() _____________________________________________________
	// The strips of the rows above and below each sample imported. A row of an edgemap with
	// Layout::Simple is band y, with its strips where all bands have them.

	void GpuEdgemap::_samplesUpdated(int sampleBegin, int sampleEnd)
	{
		if (!m_pGpuData || sampleBegin >= sampleEnd)
			return;

		const int nEdges = m_simpleEdges;

		auto rows = [&](int begin, int end)
		{
			for (int y = std::max(begin, 0); y < std::min(end, m_contentSize.h); y++)
			{
				const spx* pTop = m_positions.data() + size_t(y) * nEdges;
				_writeStrips(m_pGpuData + (size_t(m_stripsOfs) + size_t(y) * nEdges) * 4, pTop, pTop + nEdges, nEdges);

				// All rows have a band of as many edges, so all have a table or none.

				if (m_skipOfs != 0)
					_writeSkipTables(m_pGpuData + (size_t(m_skipOfs) + size_t(y) * _skipEntries(1, _skipCells())) * 4, y);
			}
		};

		rows(sampleBegin - 1, sampleEnd);

		// When tiling, the first sample is the bottom of the last row too.

		if (m_bTiling && sampleBegin == 0)
			rows(m_contentSize.h - 1, m_contentSize.h);
	}

	//____ _edgeColorsUpdated() __________________________________________________

	void GpuEdgemap::_edgeColorsUpdated()
	{
		if (m_pGpuData)
			_writeColorIndexes();
	}

	//____ _colorsUpdated() ______________________________________________________
	// Colors that have a Tint have a slot for its block. If those are not the colors that had
	// one when the buffer was made, a new one is.

	void GpuEdgemap::_colorsUpdated(int begin, int end)
	{
		if (!m_pGpuData)
			return;

		int slot = 0;
		bool bSame = (m_tintSlots.size() == m_tints.size());

		for (size_t i = 0; i < m_tints.size() && bSame; i++)
			bSame = (m_tintSlots[i] == (m_tints[i] ? slot++ : -1));

		if (!bSame)
			_rebuild();
		else
			_writeColors(begin, end);
	}

	//____ _rebuild() ____________________________________________________________
	//
	// Gets a new buffer for the content as it is and fills all of it in. Nothing is carried
	// over from the buffer it replaces: a buffer is only ever written to, as it may be in
	// memory that is very slow to read, like the write-combined memory of an upload heap in
	// D3D12.

	bool GpuEdgemap::_rebuild()
	{
		const int nColors = int(m_colors.size());
		const int nBands = int(m_bands.size());

		size_t nStrips = 0;

		for (const BandData& band : m_bands)
			nStrips += band.nEdges();

		m_tintSlots.assign(nColors, -1);

		int nSlots = 0;

		for (int i = 0; i < nColors; i++)
		{
			if (m_tints[i])
				m_tintSlots[i] = int16_t(nSlots++);
		}

		m_bandsOfs = 1 + m_contentSize.h;
		m_stripsOfs = m_bandsOfs + nBands;
		m_positionsDelta = int(nStrips);
		m_colorIndexOfs = m_stripsOfs + int(nStrips) * 2;
		m_flatColorsOfs = m_colorIndexOfs + int((m_edgeColors.size() + 3) / 4);
		m_tintTableOfs = m_flatColorsOfs + nColors + 1;
		m_tintSlotsOfs = m_tintTableOfs + nColors + 1;

		size_t entries = size_t(m_tintSlotsOfs) + size_t(nSlots) * c_tintSlotSize;

		// Skip tables, for rows that have many edges in a band.

		const int nCells = _skipCells();

		auto hasSkipTables = [this](int row)
		{
			for (int b = 0; b < rowBands(row); b++)
			{
				if (m_bands[(m_rows[row] >> 8) + b].nEdges() > c_maxUnskippedEdges)
					return true;
			}
			return false;
		};

		m_skipOfs = 0;

		for (int y = 0; y < m_contentSize.h; y += sameRows(y))
		{
			if (hasSkipTables(y))
			{
				if (m_skipOfs == 0)
					m_skipOfs = int(entries);

				entries += _skipEntries(rowBands(y), nCells);
			}
		}

		const size_t bytes = entries * 4 * sizeof(float);

		float * pNew = _allocBuffer(bytes);

		if (!pNew)
			return false;

		memset(pNew, 0, bytes);

		_commitBuffer();
		m_pGpuData = pNew;

		// Header

		pNew[0] = float(m_colorIndexOfs);
		pNew[1] = float(m_flatColorsOfs);
		pNew[2] = float(m_tintTableOfs);
		pNew[3] = float(m_positionsDelta);

		// Rows: an empty one has no bands, wherever it says they are.

		float * pRow = pNew + 4;
		size_t skip = m_skipOfs;

		for (int y = 0; y < m_contentSize.h; )
		{
			const int nSame = sameRows(y);
			const bool bSkip = m_skipOfs != 0 && hasSkipTables(y);

			for (int i = 0; i < nSame; i++)
			{
				*pRow++ = float(m_bandsOfs + int(m_rows[y] >> 8));
				*pRow++ = float(m_rows[y] & 0xFF);
				*pRow++ = bSkip ? float(skip) : 0.f;
				*pRow++ = bSkip ? float(nCells) : 0.f;
			}

			if (bSkip)
			{
				_writeSkipTables(pNew + skip * 4, y);
				skip += _skipEntries(rowBands(y), nCells);
			}

			y += nSame;
		}

		// Bands and their strips.

		float * pBand = pNew + size_t(m_bandsOfs) * 4;
		size_t strip = m_stripsOfs;

		for (const BandData& band : m_bands)
		{
			const int nEdges = band.nEdges();

			*pBand++ = float(strip);
			*pBand++ = float(nEdges);
			*pBand++ = band.height() / float(c_fullHeight);
			*pBand++ = float(band.colors());

			const spx* pTop = m_positions.data() + band.top;

			_writeStrips(pNew + strip * 4, pTop, pTop + nEdges, nEdges);
			strip += nEdges;
		}

		_writeColorIndexes();
		_writeColors(0, nColors);
		return true;
	}

	//____ _writeStrips() ________________________________________________________
	// The strip of each edge of a band, from where the edges are at its top and at its bottom.

	void GpuEdgemap::_writeStrips(float* pOut, const spx* pTop, const spx* pBottom, int nEdges)
	{
		// The positions as they are, for warps, as far after the strips as there are strips.

		float * pPositions = pOut + size_t(m_positionsDelta) * 4;

		for (int i = 0; i < nEdges; i++)
		{
			*pPositions++ = pTop[i] / 64.f;
			*pPositions++ = pBottom[i] / 64.f;
			*pPositions++ = 0.f;
			*pPositions++ = 0.f;
		}

		for (int i = 0; i < nEdges; i++)
		{
			int edgeIn = pTop[i];
			int edgeOut = pBottom[i];

			if (edgeIn > edgeOut)
				std::swap(edgeIn, edgeOut);

			float increment = edgeOut == edgeIn ? 100.f : 64.f / (edgeOut - edgeIn);
			float beginAdder;
			float endAdder;

			if ((edgeOut & 0xFFFFFFC0) == (edgeIn & 0xFFFFFFC0))
			{
				float firstPixelCoverage = ((64 - (edgeOut & 0x3F)) + (edgeOut - edgeIn) / 2) / 64.f;

				beginAdder = increment * (edgeIn & 0x3F) / 64.f + firstPixelCoverage;
				endAdder = beginAdder;
			}
			else
			{
				int height = 64 - (edgeIn & 0x3F);
				int width = (int)(increment * height);
				float firstPixelCoverage = (height * width) / (2 * 4096.f);
				float lastPixelCoverage = 1.f - (edgeOut & 0x3F) * increment * (edgeOut & 0x3F) / (2 * 4096.f);

				beginAdder = increment * (edgeIn & 0x3F) / 64.f + firstPixelCoverage;
				endAdder = lastPixelCoverage - (1.f - (edgeOut & 0x3F) * increment / 64.f);
			}

			*pOut++ = edgeIn / 64.f;				// Where the edge begins, in pixels.
			*pOut++ = increment;
			*pOut++ = beginAdder;
			*pOut++ = endAdder;
		}
	}

	//____ _writeSkipTables() ____________________________________________________
	// The tables of a row, one after the other for each band. An edge that is not all to the left
	// of a cell ends the search for it, so edges after it that are, as they can be where edges
	// are not in order, are left for the shader to go through.

	void GpuEdgemap::_writeSkipTables(float* pOut, int row) const
	{
		const int nCells = _skipCells();
		const BandData* pBand = m_bands.data() + (m_rows[row] >> 8);

		for (int b = 0; b < rowBands(row); b++, pBand++)
		{
			const int nEdges = pBand->nEdges();
			const spx* pTop = m_positions.data() + pBand->top;
			const spx* pBottom = pTop + nEdges;

			int edge = 0;

			for (int cell = 0; cell < nCells; cell++)
			{
				const spx begin = cell * c_skipCell * 64;

				while (edge < nEdges && pTop[edge] <= begin && pBottom[edge] <= begin)
					edge++;

				*pOut++ = float(edge);
			}
		}
	}

	//____ _writeColorIndexes() __________________________________________________
	// The color right of each edge, as Edgemap has them and at the same places, four to an
	// entry. One there is no color for is none.

	void GpuEdgemap::_writeColorIndexes()
	{
		const int nColors = int(m_colors.size());

		float * pOut = m_pGpuData + size_t(m_colorIndexOfs) * 4;

		for (uint8_t color : m_edgeColors)
			*pOut++ = float(color <= nColors ? color : 0);
	}

	//____ _writeColors() ________________________________________________________
	// Flat colors, tint table entries and tint blocks of the given colors, which are one
	// further on in the buffer than in the edgemap, where none is first.

	void GpuEdgemap::_writeColors(int begin, int end)
	{
		const RectSPX rect(0, 0, m_contentSize.w * 64, m_contentSize.h * 64);

		for (int i = begin; i < end; i++)
		{
			float * pFlat = m_pGpuData + size_t(m_flatColorsOfs + 1 + i) * 4;
			float * pTable = m_pGpuData + size_t(m_tintTableOfs + 1 + i) * 4;

			m_colors[i].toLinearFloat(pFlat);		// Colors are sRGB, but we blend in linear.

			int blockOfs = -1;

			if (m_tints[i] && m_tintSlots[i] >= 0)
			{
				uint16_t	words[TintTools::c_maxEncodedTintWords];
				Color		colors[TintTools::c_maxEncodedTintColors];
				int			nTintColors;

				const Tint_p pTint = m_axis == Axis::Y ? TintTools::transposed(m_tints[i]) : m_tints[i];

				TintTools::encodeTint(pTint, rect, words, colors, nTintColors);

				const Color* pColors = colors;
				TintTools::DecodedTint decoded;
				TintTools::decodeTint(words, pColors, decoded);

				if (decoded.nLayers > 0)
				{
					blockOfs = m_tintSlotsOfs + m_tintSlots[i] * c_tintSlotSize;
					TintTools::writeGpuTintBlock(decoded, m_pGpuData + size_t(blockOfs) * 4);
				}
			}

			pTable[0] = float(blockOfs);
			pTable[1] = 0.f;
			pTable[2] = 0.f;
			pTable[3] = 0.f;
		}

		// None is flat too.

		m_pGpuData[size_t(m_tintTableOfs) * 4] = -1.f;
	}

} // namespace wax
