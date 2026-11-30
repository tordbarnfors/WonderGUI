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
#include <wax_rastermap.h>
#include <wax_base.h>

#include <algorithm>

namespace wax
{

	const TypeInfo Rastermap::TYPEINFO = { "Rastermap", &Object::TYPEINFO };

	//____ create() ____________________________________________________________

	Rastermap_p	Rastermap::create(const Blueprint& blueprint)
	{
		if (blueprint.size.w < 1 || blueprint.size.h < 1 || blueprint.size.w > c_maxWidth || blueprint.colors < 1 || blueprint.colors > c_maxColors ||
			blueprint.edges < 0 || blueprint.edges > 0xFFFF)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Rastermap needs a size of at least one pixel, at most maxWidth() wide, 1 to maxColors() colors and at most 65535 edges in a row.",
				nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
			return nullptr;
		}

		return Rastermap_p(new Rastermap(blueprint));
	}

	//____ constructor _________________________________________________________

	Rastermap::Rastermap(const Blueprint& bp)
	{
		m_size = bp.size;
		m_colors.assign(bp.colors, Color::Black);
		m_simpleEdges = bp.edges;

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		if (m_simpleEdges > 0)
		{
			// All edges at the right side, so nothing of any color.

			m_positions.assign(size_t(m_size.h + 1) * m_simpleEdges, spx(m_size.w) * 64);
			m_edgeColors.resize(m_simpleEdges);

			for (int i = 0; i < m_simpleEdges; i++)
				m_edgeColors[i] = uint8_t(i < bp.colors ? i + 1 : 0);

			m_row = m_size.h;
			m_nbBands = m_size.h;
			m_nbEdges = m_size.h * m_simpleEdges;
			m_maxBands = 1;
			m_maxEdges = m_simpleEdges;
		}
		else
		{
			beginContent();
			endContent();
		}
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& Rastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setColors() ________________________________________________________

	bool Rastermap::setColors(int begin, int end, const Color* pColors)
	{
		if (begin < 0 || end > int(m_colors.size()) || begin > end || !pColors)
			return false;

		std::copy(pColors, pColors + (end - begin), m_colors.begin() + begin);
		return true;
	}

	//____ setSamples() _______________________________________________________

	bool Rastermap::setSamples(int sampleBegin, int sampleEnd, const spx* pPositions)
	{
		if (m_simpleEdges == 0 || sampleBegin < 0 || sampleEnd > m_size.h + 1 || sampleBegin > sampleEnd || !pPositions)
			return false;

		const spx limit = spx(m_size.w) * 64;

		spx* pDest = m_positions.data() + size_t(sampleBegin) * m_simpleEdges;

		for (int sample = sampleBegin; sample < sampleEnd; sample++)
		{
			spx previous = 0;

			for (int i = 0; i < m_simpleEdges; i++)
			{
				previous = std::min(std::max(*pPositions++, previous), limit);
				*pDest++ = previous;
			}
		}

		return true;
	}

	//____ setEdgeColor() _____________________________________________________

	bool Rastermap::setEdgeColor(int edge, int color)
	{
		if (edge < 0 || edge >= m_simpleEdges || color < 0 || color > c_maxColors)
			return false;

		m_edgeColors[edge] = uint8_t(color);
		return true;
	}

	//____ contentBytes() _____________________________________________________

	int Rastermap::contentBytes() const
	{
		return int(m_positions.size() * sizeof(spx) + m_edgeColors.size() + m_bands.size() * sizeof(BandData) +
				   m_rowFirstBand.size() * sizeof(uint32_t) + m_rowBands.size());
	}

	//____ beginContent() _____________________________________________________

	void Rastermap::beginContent()
	{
		if (m_simpleEdges > 0)
			return;

		m_positions.clear();
		m_edgeColors.clear();
		m_bands.clear();

		m_rowFirstBand.assign(m_size.h, 0);
		m_rowBands.assign(m_size.h, 0);

		m_row = -1;
		m_bRowOpen = false;
		m_bBandOpen = false;
		m_prevRow = -1;

		m_nbBands = 0;
		m_nbEdges = 0;
		m_maxBands = 0;
		m_maxEdges = 0;
	}

	//____ beginRow() _________________________________________________________

	void Rastermap::beginRow()
	{
		if (m_simpleEdges > 0)
			return;

		_endRow();

		if (m_row + 1 >= m_size.h)
			return;

		m_row++;
		m_bRowOpen = true;

		m_rowBandsStart = m_bands.size();
		m_rowPositionsStart = m_positions.size();
		m_rowColorsStart = m_edgeColors.size();
	}

	//____ addBand() __________________________________________________________

	void Rastermap::addBand(int height)
	{
		if (!m_bRowOpen)
			return;

		_endBand();

		if (int(m_bands.size() - m_rowBandsStart) >= c_maxRowBands)
			return;

		m_bBandOpen = true;
		m_bandHeight = std::min(std::max(height, 0), c_fullHeight);

		m_bandTop.clear();
		m_bandBottom.clear();
		m_bandColors.clear();

		m_nbBands++;
		m_maxBands = std::max(m_maxBands, int(m_bands.size() - m_rowBandsStart) + 1);
	}

	//____ addEdge() __________________________________________________________

	void Rastermap::addEdge(spx xTop, spx xBottom, int color)
	{
		if (!m_bBandOpen || m_bandTop.size() >= 0xFFFF)
			return;

		const spx limit = spx(m_size.w) * 64;

		m_bandTop.push_back(std::min(std::max(xTop, spx(0)), limit));
		m_bandBottom.push_back(std::min(std::max(xBottom, spx(0)), limit));
		m_bandColors.push_back(uint8_t(color));

		m_nbEdges++;
		m_maxEdges = std::max(m_maxEdges, int(m_bandTop.size()));
	}

	//____ endContent() _______________________________________________________

	void Rastermap::endContent()
	{
		if (m_simpleEdges > 0)
			return;

		_endRow();
		m_row = m_size.h;
	}

	//____ _addPositions() ____________________________________________________
	// Where list is in m_positions: at one of the candidates if it is what is there already,
	// otherwise added.

	uint32_t Rastermap::_addPositions(const std::vector<spx>& list, const uint32_t* pCandidates, int nCandidates)
	{
		for (int i = 0; i < nCandidates; i++)
		{
			const size_t at = pCandidates[i];

			if (at + list.size() <= m_positions.size() && std::equal(list.begin(), list.end(), m_positions.begin() + at))
				return uint32_t(at);
		}

		const uint32_t at = uint32_t(m_positions.size());
		m_positions.insert(m_positions.end(), list.begin(), list.end());
		return at;
	}

	//____ _endBand() _________________________________________________________
	// The lists of the band are looked for where edges that go on would have them: its top
	// is often the bottom of the band before it, or its top where edges are upright, and its
	// bottom the same or its own top. Colors are often those of the band before.

	void Rastermap::_endBand()
	{
		if (!m_bBandOpen)
			return;

		m_bBandOpen = false;

		BandData band;
		band.height = uint16_t(m_bandHeight);
		band.nEdges = uint16_t(m_bandTop.size());
		band.top = 0;
		band.bottom = 0;
		band.colors = 0;

		if (band.nEdges > 0)
		{
			uint32_t candidates[3];
			int nCandidates = 0;

			if (!m_bands.empty() && m_bands.back().nEdges > 0)
			{
				candidates[nCandidates++] = m_bands.back().bottom;
				candidates[nCandidates++] = m_bands.back().top;
			}

			band.top = _addPositions(m_bandTop, candidates, nCandidates);

			candidates[nCandidates++] = band.top;
			band.bottom = _addPositions(m_bandBottom, candidates, nCandidates);

			const size_t previous = (!m_bands.empty() && m_bands.back().nEdges > 0) ? m_bands.back().colors : m_edgeColors.size();

			if (previous + m_bandColors.size() <= m_edgeColors.size() && std::equal(m_bandColors.begin(), m_bandColors.end(), m_edgeColors.begin() + previous))
				band.colors = uint32_t(previous);
			else
			{
				band.colors = uint32_t(m_edgeColors.size());
				m_edgeColors.insert(m_edgeColors.end(), m_bandColors.begin(), m_bandColors.end());
			}
		}

		m_bands.push_back(band);
	}

	//____ _sameBand() ________________________________________________________

	bool Rastermap::_sameBand(const BandData& a, const BandData& b) const
	{
		if (a.height != b.height || a.nEdges != b.nEdges)
			return false;

		const auto positions = m_positions.begin();
		const auto colors = m_edgeColors.begin();
		const int n = a.nEdges;

		return (a.top == b.top || std::equal(positions + a.top, positions + a.top + n, positions + b.top)) &&
			   (a.bottom == b.bottom || std::equal(positions + a.bottom, positions + a.bottom + n, positions + b.bottom)) &&
			   (a.colors == b.colors || std::equal(colors + a.colors, colors + a.colors + n, colors + b.colors));
	}

	//____ _endRow() __________________________________________________________
	// A row that is the same as the one before it is that row: what it added is taken back.

	void Rastermap::_endRow()
	{
		if (!m_bRowOpen)
			return;

		_endBand();
		m_bRowOpen = false;

		const int nBands = int(m_bands.size() - m_rowBandsStart);

		if (nBands == 0)
		{
			m_prevRow = -1;
			return;
		}

		if (m_prevRow >= 0 && m_rowBands[m_prevRow] == nBands)
		{
			const BandData* pPrev = m_bands.data() + m_rowFirstBand[m_prevRow];
			const BandData* pMine = m_bands.data() + m_rowBandsStart;

			bool bSame = true;

			for (int i = 0; i < nBands && bSame; i++)
				bSame = _sameBand(pPrev[i], pMine[i]);

			if (bSame)
			{
				m_bands.resize(m_rowBandsStart);
				m_positions.resize(m_rowPositionsStart);
				m_edgeColors.resize(m_rowColorsStart);

				m_rowFirstBand[m_row] = m_rowFirstBand[m_prevRow];
				m_rowBands[m_row] = uint8_t(nBands);
				m_prevRow = m_row;
				return;
			}
		}

		m_rowFirstBand[m_row] = uint32_t(m_rowBandsStart);
		m_rowBands[m_row] = uint8_t(nBands);
		m_prevRow = m_row;
	}
}
