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
#include <wax_edgemap.h>
#include <wax_enumextras.h>
#include <wax_base.h>

#include <algorithm>
#include <climits>
#include <type_traits>

namespace wax
{

	const TypeInfo Edgemap::TYPEINFO = { "Edgemap", &Object::TYPEINFO };

	//____ _validateBlueprint() ________________________________________________

	bool Edgemap::_validateBlueprint(const Blueprint& blueprint)
	{
		if (blueprint.axis != Axis::X && blueprint.axis != Axis::Y)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Edgemap needs an axis, X or Y.",
				nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		const int rowLength = blueprint.axis == Axis::Y ? blueprint.size.h : blueprint.size.w;
		const int nRows = blueprint.axis == Axis::Y ? blueprint.size.w : blueprint.size.h;

		if (rowLength < 1 || nRows < 1 || rowLength > c_maxWidth || blueprint.colors < 1 || blueprint.colors > c_maxColors)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Edgemap needs a size of at least one pixel, rows at most maxWidth() long, and 1 to maxColors() colors.",
				nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		if (blueprint.layout == Layout::Simple ? (blueprint.edges < 1 || blueprint.edges > c_maxBandEdges || nRows > c_maxKeptBands) : blueprint.edges != 0)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Edgemap with Layout::Simple needs 1 to maxBandEdges() edges and at most maxKeptBands() rows, other layouts take no edges in the blueprint.",
				nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		return true;
	}

	//____ constructor _________________________________________________________

	Edgemap::Edgemap(const Blueprint& bp)
	{
		m_size = bp.size;
		m_axis = bp.axis;
		m_contentSize = m_axis == Axis::Y ? SizeI(bp.size.h, bp.size.w) : bp.size;
		m_colors.assign(bp.colors, Color::Black);
		m_tints.resize(bp.colors);
		m_layout = bp.layout;
		m_bTiling = bp.tiling && bp.layout == Layout::Simple;
		m_simpleEdges = bp.layout == Layout::Simple ? bp.edges : 0;

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		if (m_layout == Layout::Simple)
		{
			// What Layout::Simple guarantees: row y is band y, a whole row, with its top list
			// at y * edges and so its bottom list where the next row has its top, and the one
			// list of colors. All edges at the right side, so nothing of any color.

			const int n = m_simpleEdges;

			m_positions.assign(size_t(m_contentSize.h + 1) * n, spx(m_contentSize.w) * 64);
			m_edgeColors.resize(n);

			for (int i = 0; i < n; i++)
				m_edgeColors[i] = uint8_t(i < bp.colors ? i + 1 : 0);

			m_bands.resize(m_contentSize.h);
			m_rows.resize(m_contentSize.h);

			for (int y = 0; y < m_contentSize.h; y++)
			{
				m_bands[y] = { uint32_t(y) * n, (uint32_t(n) << 18) | (uint32_t(c_fullHeight - 1) << 26) };
				m_rows[y] = (uint32_t(y) << 8) | 1;
			}

			m_row = m_contentSize.h;
			m_nbBands = m_contentSize.h;
			m_nbEdges = m_contentSize.h * n;
			m_maxBands = 1;
			m_maxEdges = n;
		}
		else
		{
			beginContent();
			endContent();
		}
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& Edgemap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ contentFlip() ______________________________________________________
	/*
		With Axis::Y x and y have changed places in the content, which is turned back by
		GfxFlip::Rot90FlipX. This is that followed by the flip given.
	*/

	GfxFlip Edgemap::contentFlip(GfxFlip flip) const
	{
		static const GfxFlip s_flips[GfxFlip_size] =
		{
			GfxFlip::Rot90FlipX,		// None
			GfxFlip::Rot90,				// FlipX
			GfxFlip::Rot270,			// FlipY
			GfxFlip::FlipX,				// Rot90
			GfxFlip::None,				// Rot90FlipX
			GfxFlip::Rot180,			// Rot90FlipY
			GfxFlip::Rot90FlipY,		// Rot180
			GfxFlip::Rot270,			// Rot180FlipX
			GfxFlip::Rot90,				// Rot180FlipY
			GfxFlip::FlipY,				// Rot270
			GfxFlip::Rot180,			// Rot270FlipX
			GfxFlip::None				// Rot270FlipY
		};

		return m_axis == Axis::Y && int(flip) >= 0 && int(flip) < GfxFlip_size ? s_flips[int(flip)] : flip;
	}

	//____ setColors() ________________________________________________________

	bool Edgemap::setColors(int begin, int end, const Color* pColors)
	{
		if (begin < 0 || end > int(m_colors.size()) || begin > end || !pColors)
			return false;

		std::copy(pColors, pColors + (end - begin), m_colors.begin() + begin);

		for (int i = begin; i < end; i++)
		{
			if (m_tints[i])
			{
				m_tints[i] = nullptr;
				m_nbTints--;
			}
		}

		_colorsUpdated(begin, end);
		return true;
	}

	//____ setTints() _________________________________________________________

	bool Edgemap::setTints(int begin, int end, const Tint_p* pTints)
	{
		if (begin < 0 || end > int(m_colors.size()) || begin > end || !pTints)
			return false;

		for (int i = begin; i < end; i++)
		{
			const Tint_p& pTint = pTints[i - begin];

			if (!pTint)
				continue;

			if (!m_tints[i])
				m_nbTints++;

			m_tints[i] = pTint;
		}

		_colorsUpdated(begin, end);
		return true;
	}

	//____ importSamples() ____________________________________________________

	bool Edgemap::importSamples(const spx* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
	{
		return _importSamples(pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
	}

	bool Edgemap::importSamples(const float* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
	{
		return _importSamples(pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
	}

	//____ _importSamples() ___________________________________________________
	/*
		The lists of positions are in order from the left, which those that read them count
		on, so it is seen to here, for each sample that gets new edges: among the new ones an
		edge is not left of the one before it, and the edges that are not new give way. As
		the list was in order, giving way ends at the first edge that needs not move.
	*/

	template<typename T>
	bool Edgemap::_importSamples(const T* pSource, int edgeBegin, int edgeEnd, int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
	{
		const int nEdges = m_simpleEdges;

		if (m_layout != Layout::Simple || !pSource || edgeBegin < 0 || edgeBegin > edgeEnd || edgeEnd > nEdges ||
			sampleBegin < 0 || sampleBegin > sampleEnd || sampleEnd > nbSamples())
			return false;

		if (edgeBegin == edgeEnd)
			return true;

		if (samplePitch == 0)
			samplePitch = 1;

		if (edgePitch == 0)
			edgePitch = samplePitch * (sampleEnd - sampleBegin);

		const spx width = spx(m_contentSize.w) * 64;

		for (int sample = sampleBegin; sample < sampleEnd; sample++)
		{
			spx* pEdges = m_positions.data() + size_t(sample) * nEdges;
			const T* pSrc = pSource + (sample - sampleBegin) * samplePitch;

			spx previous = -c_maxSamplePosition;

			for (int i = edgeBegin; i < edgeEnd; i++)
			{
				spx position;

				if constexpr (std::is_floating_point_v<T>)
					position = spx(std::min(std::max(*pSrc * width, T(-c_maxSamplePosition)), T(c_maxSamplePosition)));
				else
					position = *pSrc;

				previous = std::min(std::max(position, previous), c_maxSamplePosition);
				pEdges[i] = previous;

				pSrc += edgePitch;
			}

			const spx first = pEdges[edgeBegin];

			for (int i = edgeBegin - 1; i >= 0 && pEdges[i] > first; i--)
				pEdges[i] = first;

			for (int i = edgeEnd; i < nEdges && pEdges[i] < previous; i++)
				pEdges[i] = previous;
		}

		// When tiling, the bottom of the last row is the first sample once more, kept after
		// the last so that all that reads the lists finds it where the bottom of a row is.

		if (m_bTiling && sampleBegin == 0 && sampleEnd > 0)
			std::copy(m_positions.begin(), m_positions.begin() + nEdges, m_positions.begin() + size_t(m_contentSize.h) * nEdges);

		_samplesUpdated(sampleBegin, sampleEnd);
		return true;
	}

	//____ exportBounds() _____________________________________________________

	void Edgemap::exportBounds(spx* pMinMaxOutput, int nSections, int sectionWidth, int firstEdge, int lastEdge, int mapOffset, int minMaxPitch) const
	{
		if (m_layout != Layout::Simple || !pMinMaxOutput || firstEdge < 0 || firstEdge >= m_simpleEdges || lastEdge < 0 || lastEdge >= m_simpleEdges || sectionWidth < 1)
			return;

		const int nEdges = m_simpleEdges;

		int section = 0;
		int sectionSamples = sectionWidth + 1;

		int startSample = -mapOffset;

		while (startSample < -sectionWidth && section < nSections)
		{
			pMinMaxOutput[0] = INT_MAX;
			pMinMaxOutput[1] = INT_MIN;
			pMinMaxOutput += minMaxPitch;

			startSample += sectionWidth;
			section++;
		}

		if (startSample < 0)
		{
			sectionSamples -= (-startSample);
			startSample = 0;
		}

		const spx* pFirstEdge = m_positions.data() + firstEdge;
		const spx* pLastEdge = m_positions.data() + lastEdge;

		while (section < nSections)
		{
			// Running out of samples in this section.

			if (startSample + sectionSamples > m_contentSize.h)
			{
				sectionSamples = (m_contentSize.h - startSample) + 1;

				if (sectionSamples <= 1)
				{
					while (section < nSections)
					{
						pMinMaxOutput[0] = INT_MAX;
						pMinMaxOutput[1] = INT_MIN;
						pMinMaxOutput += minMaxPitch;
						section++;
					}

					return;
				}
			}

			size_t sampleOfs = size_t(startSample) * nEdges;

			spx minSample = INT_MAX;
			spx maxSample = INT_MIN;

			for (int i = 0; i < sectionSamples; i++)
			{
				minSample = std::min(minSample, pFirstEdge[sampleOfs]);
				maxSample = std::max(maxSample, pLastEdge[sampleOfs]);

				sampleOfs += nEdges;
			}

			pMinMaxOutput[0] = minSample;
			pMinMaxOutput[1] = maxSample;
			pMinMaxOutput += minMaxPitch;

			section++;
			startSample += sectionSamples - 1;

			sectionSamples = sectionWidth + 1;
		}
	}

	//____ setRenderEdges() ___________________________________________________

	bool Edgemap::setRenderEdges(int nEdges)
	{
		if (nEdges < 0)
			return false;

		m_renderEdges = std::min(nEdges, c_maxBandEdges);
		_renderEdgesUpdated();
		return true;
	}

	//____ setEdgeColor() _____________________________________________________

	bool Edgemap::setEdgeColor(int edge, int color)
	{
		if (edge < 0 || edge >= m_simpleEdges || color < 0 || color > c_maxColors)
			return false;

		m_edgeColors[edge] = uint8_t(color);
		_edgeColorsUpdated();
		return true;
	}

	//____ content() __________________________________________________________

	Edgemap::Content Edgemap::content() const
	{
		static_assert(sizeof(BandData) == 2 * sizeof(uint32_t), "A band is two words.");

		Content content;

		content.pRows = m_rows.data();
		content.nRows = int(m_rows.size());
		content.pBands = reinterpret_cast<const uint32_t*>(m_bands.data());
		content.nBands = int(m_bands.size());
		content.pPositions = m_positions.data();
		content.nPositions = int(m_positions.size());
		content.pEdgeColors = m_edgeColors.data();
		content.nEdgeColors = int(m_edgeColors.size());

		return content;
	}

	//____ importContent() ____________________________________________________
	/*
		What comes in is not trusted: it may be from another process or from a stream. All that
		drawing relies on is checked before anything is taken, which is that every row has its
		bands among the bands and every band its lists inside the lists. What the writer limits
		is limited here too. The order of the edges is not checked, as it is not by the writer:
		edges out of order are drawn as best they can.
	*/

	bool Edgemap::importContent(const Content& in)
	{
		const char* pError = nullptr;

		if (m_layout != Layout::Complex)
			pError = "Content can only be imported into an Edgemap with Layout::Complex.";
		else if (in.nRows != m_contentSize.h || in.nBands < 0 || in.nPositions < 0 || in.nEdgeColors < 0 ||
				 (in.nRows > 0 && !in.pRows) || (in.nBands > 0 && !in.pBands) || (in.nPositions > 0 && !in.pPositions) || (in.nEdgeColors > 0 && !in.pEdgeColors))
			pError = "Content imported into an Edgemap is to have a row for each of its rows, and its lists.";
		else if (in.nBands > c_maxKeptBands || in.nEdgeColors > c_maxColorEntries)
			pError = "Content imported into an Edgemap has more bands or entries of color than an Edgemap can keep.";

		int nbBands = 0, nbEdges = 0, maxBands = 0, maxEdges = 0;

		if (!pError)
		{
			// Bands first, each once, then the rows by what their bands were found to have.

			for (int b = 0; b < in.nBands && !pError; b++)
			{
				const BandData band = { in.pBands[b * 2], in.pBands[b * 2 + 1] };
				const int64_t nEdges = band.nEdges();

				if (int64_t(band.top) + nEdges * 2 > in.nPositions || int64_t(band.colors()) + nEdges > in.nEdgeColors)
					pError = "Content imported into an Edgemap has a band with lists outside the lists of the content.";
			}

			for (int y = 0; y < in.nRows && !pError; y++)
			{
				const uint32_t row = in.pRows[y];
				const int n = int(row & 0xFF);
				const int64_t first = row >> 8;

				if (n == 0)
				{
					if (row != 0)
						pError = "Content imported into an Edgemap has a row without bands that is not 0.";

					continue;
				}

				if (first + n > in.nBands)
				{
					pError = "Content imported into an Edgemap has a row with bands outside the bands of the content.";
					break;
				}

				nbBands += n;
				maxBands = std::max(maxBands, n);

				for (int b = 0; b < n; b++)
				{
					const int nEdges = BandData{ 0, in.pBands[(first + b) * 2 + 1] }.nEdges();

					nbEdges += nEdges;
					maxEdges = std::max(maxEdges, nEdges);
				}
			}
		}

		if (pError)
		{
			beginContent();
			m_row = m_contentSize.h;

			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, pError, this, &TYPEINFO, __func__, __FILE__, __LINE__);

			_contentUpdated();
			return false;
		}

		// Taken. Positions are kept within the edgemap, as when written.

		beginContent();

		m_rows.assign(in.pRows, in.pRows + in.nRows);
		m_bands.resize(in.nBands);

		for (int b = 0; b < in.nBands; b++)
			m_bands[b] = { in.pBands[b * 2], in.pBands[b * 2 + 1] };

		const spx limit = spx(m_contentSize.w) * 64;

		m_positions.resize(in.nPositions);

		for (int i = 0; i < in.nPositions; i++)
			m_positions[i] = std::min(std::max(in.pPositions[i], spx(0)), limit);

		m_edgeColors.assign(in.pEdgeColors, in.pEdgeColors + in.nEdgeColors);

		m_row = m_contentSize.h;

		m_nbBands = nbBands;
		m_nbEdges = nbEdges;
		m_maxBands = maxBands;
		m_maxEdges = maxEdges;

		_contentUpdated();
		return true;
	}

	//____ contentBytes() _____________________________________________________

	int Edgemap::contentBytes() const
	{
		return int(m_positions.size() * sizeof(spx) + m_edgeColors.size() + m_bands.size() * sizeof(BandData) + m_rows.size() * sizeof(uint32_t));
	}

	//____ beginContent() _____________________________________________________

	void Edgemap::beginContent()
	{
		if (m_layout != Layout::Complex)
			return;

		m_positions.clear();
		m_edgeColors.clear();
		m_bands.clear();

		m_rows.assign(m_contentSize.h, 0);

		m_row = -1;
		m_bRowOpen = false;
		m_bBandOpen = false;
		m_bTooComplex = false;
		m_prevRow = -1;

		m_nbBands = 0;
		m_nbEdges = 0;
		m_maxBands = 0;
		m_maxEdges = 0;
	}

	//____ beginRow() _________________________________________________________

	void Edgemap::beginRow()
	{
		if (m_layout != Layout::Complex)
			return;

		_endRow();

		if (m_row + 1 >= m_contentSize.h)
			return;

		m_row++;
		m_bRowOpen = true;

		m_rowBandsStart = m_bands.size();
		m_rowPositionsStart = m_positions.size();
		m_rowColorsStart = m_edgeColors.size();
	}

	//____ addBand() __________________________________________________________

	void Edgemap::addBand(int height)
	{
		if (!m_bRowOpen)
			return;

		_endBand();

		if (height < 1 || int(m_bands.size() - m_rowBandsStart) >= c_maxRowBands)
			return;

		m_bBandOpen = true;
		m_bandHeight = std::min(height, c_fullHeight);

		m_bandTop.clear();
		m_bandBottom.clear();
		m_bandColors.clear();

		m_nbBands++;
		m_maxBands = std::max(m_maxBands, int(m_bands.size() - m_rowBandsStart) + 1);
	}

	//____ addEdge() __________________________________________________________

	void Edgemap::addEdge(spx xTop, spx xBottom, int color)
	{
		if (!m_bBandOpen)
			return;

		if (int(m_bandTop.size()) >= c_maxBandEdges)
		{
			m_bTooComplex = true;
			return;
		}

		const spx limit = spx(m_contentSize.w) * 64;

		m_bandTop.push_back(std::min(std::max(xTop, spx(0)), limit));
		m_bandBottom.push_back(std::min(std::max(xBottom, spx(0)), limit));
		m_bandColors.push_back(uint8_t(color));

		m_nbEdges++;
		m_maxEdges = std::max(m_maxEdges, int(m_bandTop.size()));
	}

	//____ endContent() _______________________________________________________

	bool Edgemap::endContent()
	{
		if (m_layout != Layout::Complex)
			return false;

		_endRow();

		const bool bTooComplex = m_bTooComplex;

		if (bTooComplex)
		{
			beginContent();

			Base::throwError(ErrorLevel::Error, ErrorCode::ResourceExhausted, "Content is too complex for an Edgemap: more than maxBandEdges() edges in a band, maxColorEntries() entries of color or maxKeptBands() bands. It is left empty.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
		}

		m_row = m_contentSize.h;
		_contentUpdated();
		return !bTooComplex;
	}

	//____ _endBand() _________________________________________________________
	// The bottom list of a band comes right after its top list. Where its edges go on from
	// the band before, its top is the bottom of that band, which is the last list there is,
	// so only its bottom is added. Colors are often those of the band before, or the first
	// of them.

	void Edgemap::_endBand()
	{
		if (!m_bBandOpen)
			return;

		m_bBandOpen = false;

		const size_t nEdges = m_bandTop.size();

		uint32_t top = 0;
		size_t colors = 0;

		if (nEdges > 0)
		{
			const BandData* pPrev = (!m_bands.empty() && m_bands.back().nEdges() > 0) ? &m_bands.back() : nullptr;

			// Top

			const size_t prevBottom = pPrev ? size_t(pPrev->top) + pPrev->nEdges() : 0;

			if (pPrev && size_t(pPrev->nEdges()) == nEdges && prevBottom + nEdges == m_positions.size() &&
				std::equal(m_bandTop.begin(), m_bandTop.end(), m_positions.begin() + prevBottom))
			{
				top = uint32_t(prevBottom);
			}
			else
			{
				top = uint32_t(m_positions.size());
				m_positions.insert(m_positions.end(), m_bandTop.begin(), m_bandTop.end());
			}

			m_positions.insert(m_positions.end(), m_bandBottom.begin(), m_bandBottom.end());

			// Colors

			colors = pPrev ? size_t(pPrev->colors()) : m_edgeColors.size();

			if (colors + nEdges > m_edgeColors.size() || !std::equal(m_bandColors.begin(), m_bandColors.end(), m_edgeColors.begin() + colors))
			{
				colors = m_edgeColors.size();

				if (colors + nEdges > size_t(c_maxColorEntries))
				{
					m_bTooComplex = true;
					colors = 0;
				}
				else
					m_edgeColors.insert(m_edgeColors.end(), m_bandColors.begin(), m_bandColors.end());
			}
		}

		m_bands.push_back({ top, uint32_t(colors) | (uint32_t(nEdges) << 18) | (uint32_t(m_bandHeight - 1) << 26) });
	}

	//____ _sameBand() ________________________________________________________

	bool Edgemap::_sameBand(const BandData& a, const BandData& b) const
	{
		if ((a.packed >> 18) != (b.packed >> 18))					// Height and number of edges.
			return false;

		const auto positions = m_positions.begin();
		const auto colors = m_edgeColors.begin();
		const int n = a.nEdges();

		return (a.top == b.top || std::equal(positions + a.top, positions + a.top + n * 2, positions + b.top)) &&
			   (a.colors() == b.colors() || std::equal(colors + a.colors(), colors + a.colors() + n, colors + b.colors()));
	}

	//____ _endRow() __________________________________________________________
	// A row that is the same as the one before it is that row: what it added is taken back.

	void Edgemap::_endRow()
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

		if (m_prevRow >= 0 && int(m_rows[m_prevRow] & 0xFF) == nBands)
		{
			const BandData* pPrev = m_bands.data() + (m_rows[m_prevRow] >> 8);
			const BandData* pMine = m_bands.data() + m_rowBandsStart;

			bool bSame = true;

			for (int i = 0; i < nBands && bSame; i++)
				bSame = _sameBand(pPrev[i], pMine[i]);

			if (bSame)
			{
				m_bands.resize(m_rowBandsStart);
				m_positions.resize(m_rowPositionsStart);
				m_edgeColors.resize(m_rowColorsStart);

				m_rows[m_row] = m_rows[m_prevRow];
				m_prevRow = m_row;
				return;
			}
		}

		if (m_bands.size() > size_t(c_maxKeptBands))
		{
			m_bTooComplex = true;
			m_bands.resize(m_rowBandsStart);
			m_prevRow = -1;
			return;
		}

		m_rows[m_row] = uint32_t(m_rowBandsStart << 8) | uint32_t(nBands);
		m_prevRow = m_row;
	}
}
