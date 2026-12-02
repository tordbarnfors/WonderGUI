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
#include <wax_edgemapshape.h>
#include <wax_device.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace wax
{
	const TypeInfo EdgemapShape::TYPEINFO = { "EdgemapShape", &Object::TYPEINFO };

	static const double	c_inside = 1e-7;				// How far from an event the rows next to it are looked at. Pixels.
	static const double	c_onLine = 1e-9;				// An event this close to a 64th of a row is on it. Pixels.
	static const double	c_fromEvent = 0.828;			// What the middle of a band tells of an edge that leaves an event: (sqrt(1/2) - 1/2) / (1/4).
	static const int	c_maxDepth = 7;					// Bands inside each other while a row is halved: 64 parts, halved six times.
	static const int	c_nScratch = 4 + c_maxDepth * 2;

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& EdgemapShape::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ bounds() ______________________________________________________________
	/**
	 * @brief Rectangle covered by the edgemap of the shape.
	 */

	RectSPX EdgemapShape::bounds() const
	{
		if( !m_pEdgemap )
			return RectSPX();

		return { m_offset, m_pEdgemap->pixelSize() * 64 };
	}

	//____ draw() ________________________________________________________________
	/**
	 * @brief Draw the shape.
	 *
	 * Calls generate(), then draws the edgemap, moved by offset, which is rounded
	 * to whole pixels.
	 */

	void EdgemapShape::draw( Device * pDevice, CoordSPX offset )
	{
		generate();

		if( m_pEdgemap )
			pDevice->drawEdgemap(m_offset + Util::roundToPixels(offset) * 64, m_pEdgemap);
	}

	//____ generate() ____________________________________________________________
	/**
	 * @brief Make changes to the shape into its edgemap.
	 *
	 * Does nothing if nothing has changed since the last generate(). If the edgemap can't be
	 * made, that is reported as an error.
	 */

	void EdgemapShape::generate()
	{
		if (!_write())
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "Failed to make the edgemap of the shape: no edgemap factory, or the shape is too complex for an edgemap.",
				this, &typeInfo(), __func__, __FILE__, __LINE__);
	}

	//____ _factoryOrDefault() ___________________________________________________

	EdgemapFactory_p EdgemapShape::_factoryOrDefault( EdgemapFactory * pFactory )
	{
		return pFactory ? EdgemapFactory_p(pFactory) : Base::defaultEdgemapFactory();
	}

	//____ placedTint() __________________________________________________________
	/*
		A Tint for a color of the edgemap, from one of the shape: with each stop multiplied
		by the color, which is the Tint multiplied by it as stops are interpolated straight,
		and with its geometry, which is relative to the rect it is placed in, moved from that
		rect to the one of the edgemap. Null if it can't be made.
	*/

	static Tint_p placedTint( Tint * pTint, Color color, const RectSPX& from, const RectSPX& to )
	{
		if (from.w <= 0 || from.h <= 0 || to.w <= 0 || to.h <= 0)
			return nullptr;

		if (from == to && color == Color::White)
			return pTint;

		if (pTint->isMix())
		{
			// A weighted sum of Tints, so each of them is made on its own.

			Tint_p	components[Tint::c_maxMixComponents];
			Tint *	pComponents[Tint::c_maxMixComponents];
			float	weights[Tint::c_maxMixComponents];

			const int nComponents = pTint->nbMixComponents();

			for (int i = 0; i < nComponents; i++)
			{
				components[i] = placedTint(pTint->mixComponent(i), color, from, to);

				if (!components[i])
					return nullptr;

				pComponents[i] = components[i];
				weights[i] = pTint->mixWeight(i);
			}

			return Tint::createMix(nComponents, pComponents, weights);
		}

		// A position p relative to the rect of the edgemap is p * scale + offset relative to
		// the rect of the shape.

		const double scaleX = double(to.w) / from.w, offsetX = double(to.x - from.x) / from.w;
		const double scaleY = double(to.h) / from.h, offsetY = double(to.y - from.y) / from.h;

		Tint::Blueprint bp;

		bp.shape = pTint->shape();
		bp.spread = pTint->spread();
		bp.radiusMode = pTint->radiusMode();

		// Linear: the position along the gradient is (p - begin) * d / |d|^2 where d is from
		// begin to end, which stays what it is if d / |d|^2 is scaled as p is.

		const CoordF begin = pTint->begin(), end = pTint->end();

		const double dx = end.x - begin.x, dy = end.y - begin.y;
		const double length2 = dx * dx + dy * dy;

		bp.begin = { float((begin.x - offsetX) / scaleX), float((begin.y - offsetY) / scaleY) };
		bp.end = bp.begin;

		if (length2 > 0)
		{
			const double vx = dx * scaleX / length2, vy = dy * scaleY / length2;
			const double v2 = vx * vx + vy * vy;

			bp.end = { float(bp.begin.x + vx / v2), float(bp.begin.y + vy / v2) };
		}

		// Radial: the center moves as any position, and the radius is a part of the sides of
		// the rect, or of the shorter of them.

		const CoordF center = pTint->center();
		const SizeF radius = pTint->radius();

		bp.center = { float((center.x - offsetX) / scaleX), float((center.y - offsetY) / scaleY) };

		if (pTint->radiusMode() == TintRadius::Circle)
		{
			const float scale = float(double(std::min(from.w, from.h)) / std::min(to.w, to.h));
			bp.radius = { radius.w * scale, radius.h * scale };
		}
		else
			bp.radius = { float(radius.w / scaleX), float(radius.h / scaleY) };

		bp.stops.assign(pTint->stops(), pTint->stops() + pTint->nbStops());

		for (auto& stop : bp.stops)
			stop.color = stop.color * color;

		return Tint::create(bp);
	}

	//____ _setShape() ___________________________________________________________

	void EdgemapShape::_setShape( const RectI& area, const Color * pColors, Tint * const * pTints, int nColors, const RectSPX& tintRect,
								  const double * pEvents, int nEvents, EdgemapFactory * pFactory, spx tolerance, bool bSameEdges )
	{
		m_area = area;
		m_colors.assign(pColors, pColors + nColors);

		m_tints.assign(nColors, nullptr);
		m_tintRect = tintRect;

		for (int i = 0; i < nColors && pTints; i++)
			m_tints[i] = pTints[i];
		m_pFactory = pFactory;
		m_tolerance = std::max(tolerance, 1) / 64.0;

		m_events.assign(pEvents, pEvents + nEvents);
		std::sort(m_events.begin(), m_events.end());

		m_bEdgesChanged = m_bEdgesChanged || !bSameEdges;
		m_bChanged = true;
	}

	//____ _write() ______________________________________________________________
	/*
		The edgemap is kept if it is as large as the area, has colors enough and nothing else
		holds it (such as a draw that isn't rendered yet). If only colors have changed, only
		they are set. Otherwise it is written anew, or a new one made and written.

		Colors left undefined are not in the edgemap: where the shape has one of them the
		edgemap has no color.
	*/

	bool EdgemapShape::_write()
	{
		if (!m_bChanged)
			return true;

		m_bChanged = false;

		// The colors of the edgemap, and which of them each color of the shape is.

		std::vector<Color>		colors;
		std::vector<Tint_p>		tints;
		std::vector<uint8_t>	indexes(m_colors.size(), 0);

		const RectSPX	edgemapRect = { m_area.x * 64, m_area.y * 64, m_area.w * 64, m_area.h * 64 };
		bool			bTints = false;

		for (size_t i = 0; i < m_colors.size(); i++)
		{
			if (m_colors[i].isUndefined())
				continue;

			colors.push_back(m_colors[i]);
			tints.push_back(m_tints[i] ? placedTint(m_tints[i], m_colors[i], m_tintRect, edgemapRect) : nullptr);
			indexes[i] = uint8_t(std::min(colors.size(), size_t(255)));

			if (tints.back())
				bTints = true;
		}

		// A color is flat until it is given a Tint, and those without one stay flat.

		auto setColors = [&]()
		{
			m_pEdgemap->setColors(0, int(colors.size()), colors.data());

			if (bTints)
				m_pEdgemap->setTints(0, int(tints.size()), tints.data());
		};

		if (colors.empty() || m_area.w <= 0 || m_area.h <= 0)
		{
			m_pEdgemap = nullptr;
			m_offset = { 0, 0 };
			m_bEdgesChanged = true;
			return true;
		}

		if (int(colors.size()) > Edgemap::maxColors() || m_area.w > Edgemap::maxWidth())
		{
			m_pEdgemap = nullptr;
			m_offset = { 0, 0 };
			m_bEdgesChanged = true;
			return false;
		}

		const bool bHeld = m_pEdgemap && m_pEdgemap->refcount() > 1;

		if (m_pEdgemap && !bHeld && !m_bEdgesChanged)
		{
			setColors();
			return true;
		}

		if (!m_pEdgemap || bHeld || m_pEdgemap->pixelSize() != m_area.size() || m_pEdgemap->nbColors() < int(colors.size()))
		{
			m_pEdgemap = m_pFactory ? m_pFactory->createEdgemap(WAXBP(Edgemap, _.colors = int(colors.size()), _.size = m_area.size())) : nullptr;

			if (!m_pEdgemap)
			{
				m_bEdgesChanged = true;
				return false;
			}
		}

		setColors();

		m_bAnythingWritten = false;

		m_pEdgemap->beginContent();
		_writeRows(indexes.data());

		const bool bOk = m_pEdgemap->endContent();

		if (!bOk || !m_bAnythingWritten)
		{
			m_pEdgemap = nullptr;
			m_offset = { 0, 0 };
			m_bEdgesChanged = true;
			return bOk;
		}

		m_offset = { m_area.x * 64, m_area.y * 64 };
		m_bEdgesChanged = false;
		return true;
	}

	//____ _regionsAt() __________________________________________________________
	// The regions of the subclass, with the last of them ending at the right side of the area.

	void EdgemapShape::_regionsAt( double y, Regions& regions ) const
	{
		_regions(y, regions);

		if (regions.empty())
			regions.push_back({ -1, 0, double(m_area.w) });
		else
			regions.back().end = double(m_area.w);
	}

	//____ _scratch() ____________________________________________________________

	EdgemapShape::Regions& EdgemapShape::_scratch( int index )
	{
		if (int(m_scratchRegions.size()) <= index)
			m_scratchRegions.resize(index + 1);

		return m_scratchRegions[index];
	}

	//____ _writeRows() __________________________________________________________
	/*
		Row by row from the top. The regions on the line between two rows are worked out once,
		for the row above it and the one below.

		Where a row has events it is written in parts. An event on a 64th of the row ends one
		part and begins the next, each with the regions a little on its side of the event. An
		event between two 64ths has that 64th written as the regions in the middle of it are,
		with edges straight down, since a row can't be divided finer.
	*/

	void EdgemapShape::_writeRows( const uint8_t * pIndexes )
	{
		m_pIndexes = pIndexes;

		m_scratchRegions.reserve(c_nScratch);		// So that they stay where they are.
		_scratch(c_nScratch - 1);

		Regions * pTop = &_scratch(0);				// The lines above and below the row.
		Regions * pBottom = &_scratch(1);
		Regions& partTop = _scratch(2);				// The ends of a part of it.
		Regions& partBottom = _scratch(3);

		bool	bTopKnown = false;					// pTop has the regions of the line above the row.
		size_t	firstEvent = 0;

		for (int row = 0; row < m_area.h; row++)
		{
			const double y = m_area.y + row;

			auto yOf = [y](int part) { return y + part / 64.0; };

			// The 64ths of the row that are broken by events.

			while (firstEvent < m_events.size() && m_events[firstEvent] < y - c_onLine)
				firstEvent++;

			m_breaks.clear();

			for (size_t i = firstEvent; i < m_events.size() && m_events[i] <= y + 1 + c_onLine; i++)
			{
				const double part = (m_events[i] - y) * 64;

				int begin = int(std::lround(part)), end = begin;

				if (std::abs(part - begin) > c_onLine * 64)
				{
					begin = int(std::floor(part));
					end = begin + 1;
				}

				if (!m_breaks.empty() && begin <= m_breaks.back().end)
					m_breaks.back().end = std::max(m_breaks.back().end, end);
				else
					m_breaks.push_back({ begin, end });
			}

			// The parts between them.

			m_rowBands.clear();
			m_rowEdges.clear();

			int		at = 0;
			bool	bAfterBreak = false;
			bool	bBottomKnown = false;

			for (size_t i = 0; i <= m_breaks.size(); i++)
			{
				const bool	bRest = i == m_breaks.size();			// What is left of the row after its breaks.
				const int	begin = bRest ? 64 : m_breaks[i].begin;
				const int	end = bRest ? 64 : m_breaks[i].end;

				if (begin > at)
				{
					const Regions * pPartTop = pTop;

					if (bAfterBreak)
					{
						_regionsAt(yOf(at) + c_inside, partTop);
						pPartTop = &partTop;
					}
					else if (!bTopKnown)
						_regionsAt(y, *pTop);

					const Regions * pPartBottom = pBottom;

					if (bRest)
					{
						_regionsAt(y + 1, *pBottom);
						bBottomKnown = true;
					}
					else
					{
						_regionsAt(yOf(begin) - c_inside, partBottom);
						pPartBottom = &partBottom;
					}

					_writeBand(y, at, begin, *pPartTop, *pPartBottom, 0, bAfterBreak, !bRest);
				}

				if (end > begin)
				{
					_regionsAt((yOf(begin) + yOf(end)) / 2, partTop);
					_addBand(end - begin, partTop, partTop);
				}

				if (!bRest)
				{
					at = end;
					bAfterBreak = true;
				}
			}

			_endRow();

			std::swap(pTop, pBottom);
			bTopKnown = bBottomKnown;
		}

		m_pIndexes = nullptr;
	}

	//____ _writeBand() __________________________________________________________
	/*
		Part of a row without events, from begin to end 64ths down it, with the regions at
		its top and at its bottom.

		The regions in the middle of it tell if edges straight through it will do: each edge
		is to be within the tolerance of where the shape has it there, measured across the
		edge. If not, it is halved.

		The middle is where a curve is farthest from a straight edge, but for two cases. An
		edge that turns in the band is farthest from it where it turns, up to twice as far
		as in the middle, so it is held to half the tolerance, and one that turns more than
		once has the band halved, as the middle tells nothing of it. And an edge that leaves
		an event as a circle leaves its top is farthest from it a quarter into the band, a
		fifth farther than in the middle, which bands next to an event are held to.
	*/

	void EdgemapShape::_writeBand( double rowY, int begin, int end, const Regions& top, const Regions& bottom, int depth, bool bEventAbove, bool bEventBelow )
	{
		if (top.size() != bottom.size())
		{
			// Not to happen: regions have begun or ended without an event.

			_addBand(end - begin, top, top);
			return;
		}

		if (end - begin > 1 && depth < c_maxDepth)
		{
			auto yOf = [&](int part) { return rowY + part / 64.0; };
			auto colorOf = [&](const Region& region) { return region.color < 0 || region.color >= int(m_colors.size()) ? 0 : int(m_pIndexes[region.color]); };

			Regions& middle = _scratch(4 + depth * 2);

			_regionsAt((yOf(begin) + yOf(end)) / 2, middle);

			bool bDivide = middle.size() != top.size();

			if (!bDivide)
			{
				const double height = (end - begin) / 64.0;
				const double limit = m_tolerance * m_tolerance * (bEventAbove || bEventBelow ? c_fromEvent * c_fromEvent : 1.0);

				for (size_t i = 0; i + 1 < top.size(); i++)
				{
					const double across = bottom[i].end - top[i].end;
					const double off = middle[i].end - (top[i].end + bottom[i].end) / 2;

					// How far the middle is from the edge, measured across the edge.

					const int	 turns = std::abs(top[i].turns - bottom[i].turns);
					const double allowed = turns == 0 ? limit : limit / 4;

					if ((turns > 1 || off * off * height * height > allowed * (height * height + across * across)) && colorOf(top[i]) != colorOf(top[i + 1]))
					{
						bDivide = true;
						break;
					}
				}
			}

			if (bDivide)
			{
				const int half = (begin + end) / 2;

				// The middle is also where it is halved, unless it is an odd number of 64ths.

				const Regions * pLine = &middle;

				if ((begin + end) & 1)
				{
					Regions& line = _scratch(5 + depth * 2);
					_regionsAt(yOf(half), line);
					pLine = &line;
				}

				_writeBand(rowY, begin, half, top, *pLine, depth + 1, bEventAbove, false);
				_writeBand(rowY, half, end, *pLine, bottom, depth + 1, false, bEventBelow);
				return;
			}
		}

		_addBand(end - begin, top, bottom);
	}

	//____ _addBand() ____________________________________________________________
	// A band of the row with its edges, kept until the row ends. An edge is where a region
	// begins that has another color than the one before it, counting what is left of the
	// first as without color. Regions that have no width in the band are left out.

	void EdgemapShape::_addBand( int height, const Regions& top, const Regions& bottom )
	{
		const double width = m_area.w * 64;

		auto position = [&](double pixels) { return spx(std::min(std::max(pixels * 64 + 0.5, 0.0), width)); };		// Rounded, as it isn't negative.
		auto colorOf = [&](const Region& region) { return region.color < 0 || region.color >= int(m_colors.size()) ? 0 : int(m_pIndexes[region.color]); };

		const int firstEdge = int(m_rowEdges.size());

		int color = 0;
		spx topAt = 0, bottomAt = 0;				// Where the region begins.
		double topBefore = 0, bottomBefore = 0;		// The same as the shape has it.

		for (size_t i = 0; i < top.size(); i++)
		{
			// Most regions without width end exactly where the one before them does.

			if (top[i].end == topBefore && bottom[i].end == bottomBefore)
				continue;

			topBefore = top[i].end;
			bottomBefore = bottom[i].end;

			// Edges are kept in order, which rounding to spx may not.

			const spx topEnd = std::max(position(top[i].end), topAt);
			const spx bottomEnd = std::max(position(bottom[i].end), bottomAt);

			if (topEnd == topAt && bottomEnd == bottomAt)
				continue;

			const int regionColor = colorOf(top[i]);

			if (regionColor != color)
			{
				m_rowEdges.push_back({ topAt, bottomAt, regionColor });
				color = regionColor;
			}

			topAt = topEnd;
			bottomAt = bottomEnd;
		}

		// Bands with nothing in them are one.

		if (firstEdge == int(m_rowEdges.size()) && !m_rowBands.empty() && m_rowBands.back().nEdges == 0)
			m_rowBands.back().height += height;
		else
			m_rowBands.push_back({ height, firstEdge, int(m_rowEdges.size()) - firstEdge });
	}

	//____ _endRow() _____________________________________________________________
	// Writes the bands of the row. Bands with nothing in them are written where a band with
	// something follows, as bands are stacked from the top of their row.

	void EdgemapShape::_endRow()
	{
		int nBands = int(m_rowBands.size());

		while (nBands > 0 && m_rowBands[nBands - 1].nEdges == 0)
			nBands--;

		m_pEdgemap->beginRow();

		for (int b = 0; b < nBands; b++)
		{
			const Band& band = m_rowBands[b];

			m_pEdgemap->addBand(band.height);

			for (int e = 0; e < band.nEdges; e++)
			{
				const BandEdge& edge = m_rowEdges[band.firstEdge + e];
				m_pEdgemap->addEdge(edge.top, edge.bottom, edge.color);
			}
		}

		if (nBands > 0)
			m_bAnythingWritten = true;
	}

} // namespace wax
