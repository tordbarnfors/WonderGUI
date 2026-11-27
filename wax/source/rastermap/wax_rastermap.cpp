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
		if (blueprint.size.w < 1 || blueprint.size.h < 1 || blueprint.size.w > c_maxWidth || blueprint.colors < 1 || blueprint.colors > c_maxColors)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Rastermap needs a size of at least one pixel, at most maxWidth() wide, and 1 to maxColors() colors.",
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

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		beginContent();
		endContent();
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

	//____ beginContent() _____________________________________________________

	void Rastermap::beginContent()
	{
		m_data.clear();
		m_data.push_back(0);

		m_rowOffsets.assign(m_size.h, 0);

		m_row = -1;
		m_bandStart = -1;
		m_prevStart = 0;

		m_nbBands = 0;
		m_nbEdges = 0;
		m_maxBands = 0;
		m_maxEdges = 0;
	}

	//____ beginRow() _________________________________________________________

	void Rastermap::beginRow()
	{
		_endRow();

		if (m_row + 1 >= m_size.h)
			return;

		m_row++;
		m_rowStart = int(m_data.size());
		m_data.push_back(0);
	}

	//____ addBand() __________________________________________________________

	void Rastermap::addBand(int height)
	{
		if (m_row < 0 || m_row >= m_size.h || m_rowStart == 0)
			return;

		m_bandStart = int(m_data.size());
		m_data.push_back(uint16_t(std::min(std::max(height, 0), c_fullHeight)));
		m_data.push_back(0);

		m_data[m_rowStart]++;
		m_nbBands++;
		m_maxBands = std::max(m_maxBands, int(m_data[m_rowStart]));
	}

	//____ addEdge() __________________________________________________________

	void Rastermap::addEdge(spx xTop, spx xBottom, int color)
	{
		if (m_bandStart < 0)
			return;

		const spx limit = m_size.w * 64;

		xTop = std::min(std::max(xTop, spx(0)), limit);
		xBottom = std::min(std::max(xBottom, spx(0)), limit);

		m_data.push_back(uint16_t(xTop & 0xFFFF));
		m_data.push_back(uint16_t(xBottom & 0xFFFF));
		m_data.push_back(uint16_t(((xTop >> 16) & 0xF) | (((xBottom >> 16) & 0xF) << 4) | ((color & 0xFF) << 8)));

		m_data[m_bandStart + 1]++;
		m_nbEdges++;
		m_maxEdges = std::max(m_maxEdges, int(m_data[m_bandStart + 1]));
	}

	//____ endContent() _______________________________________________________

	void Rastermap::endContent()
	{
		_endRow();
		m_row = m_size.h;
	}

	//____ _endRow() __________________________________________________________
	// A row without bands is the one all empty rows are, and a row that is the same as the
	// one before it is that row.

	void Rastermap::_endRow()
	{
		if (m_row >= 0 && m_row < m_size.h && m_rowStart > 0)
		{
			const int length = int(m_data.size()) - m_rowStart;

			if (m_data[m_rowStart] == 0)
			{
				m_data.pop_back();
				m_prevStart = 0;
			}
			else if (m_prevStart > 0 && m_rowStart - m_prevStart == length &&
					 std::equal(m_data.begin() + m_rowStart, m_data.end(), m_data.begin() + m_prevStart))
			{
				m_data.resize(m_rowStart);
				m_rowOffsets[m_row] = uint32_t(m_prevStart);
			}
			else
			{
				m_rowOffsets[m_row] = uint32_t(m_rowStart);
				m_prevStart = m_rowStart;
			}
		}

		m_rowStart = 0;
		m_bandStart = -1;
	}
}
