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
#include <wax_edgemapring.h>
#include <wax_base.h>
#include <wax_backend.h>

#include <algorithm>
#include <cmath>

namespace wax
{
	const TypeInfo EdgemapRing::TYPEINFO = { "EdgemapRing", &EdgemapShape::TYPEINFO };

	static const double c_pi = 3.14159265358979323846;
	static const double c_pastCenter = 1e-9;				// How far below the center a row through it is taken to be. Pixels.

	//____ create() ______________________________________________________________

	EdgemapRing_p EdgemapRing::create( const Blueprint& blueprint, const RingSpec& spec )
	{
		EdgemapRing_p p( new EdgemapRing(blueprint) );

		if (!p->_setSpec(spec) || !p->_write())
			return nullptr;

		return p;
	}

	//____ constructor ___________________________________________________________

	EdgemapRing::EdgemapRing( const Blueprint& bp ) : m_pFactory(_factoryOrDefault(bp.factory)), m_tolerance(bp.tolerance)
	{
		if (bp.finalizer)
			setFinalizer(bp.finalizer);
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& EdgemapRing::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ update() ______________________________________________________________
	/**
	 * @brief Change the ring.
	 *
	 * The change reaches the edgemap when generated, see EdgemapShape. If only colors have
	 * changed, only they are set. Otherwise the edgemap is written anew.
	 *
	 * @return False if the spec is invalid, has more than c_maxSlices slices or is too wide
	 * for an edgemap, in which case the ring is left as it was.
	 */

	bool EdgemapRing::update( const RingSpec& spec )
	{
		return _setSpec(spec);
	}

	//____ _setSpec() ____________________________________________________________

	bool EdgemapRing::_setSpec( const RingSpec& spec )
	{
		if (spec.nSlices < 0 || (spec.nSlices > 0 && !spec.pSlices))
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Invalid slices.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		if (spec.nSlices > c_maxSlices)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Too many slices for a ring.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		if (spec.rect.w > Edgemap::maxWidth() * 64)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Ring is too wide for an edgemap.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		if (m_bHasSpec && _isSameSpec(spec))
			return true;

		const bool bSameEdges = m_bHasSpec && _isSameEdges(spec);

		_prepare(spec);

		// Level edges, the center, and the top and bottom of each circle.

		double	events[13] = { m_top, m_bottom, m_centerY, m_insetTop, m_insetBottom };
		int		nEvents = m_bSquare ? 5 : 3;

		for (int i = m_bSquare ? 2 : 0; i < 4; i++)
		{
			if (m_radius[i] > 0)
			{
				events[nEvents++] = m_centerY - m_radius[i];
				events[nEvents++] = m_centerY + m_radius[i];
			}
		}

		_setShape(m_area, m_colors.data(), m_tints.data(), int(m_colors.size()), spec.rect, events, nEvents, m_pFactory, m_tolerance, bSameEdges);

		m_bHasSpec = true;
		return true;
	}

	//____ _isSameSpec() _________________________________________________________

	bool EdgemapRing::_isSameSpec( const RingSpec& spec ) const
	{
		if (!_isSameEdges(spec) || spec.outlineColor != m_spec.outlineColor || spec.hubColor != m_spec.hubColor || spec.backColor != m_spec.backColor
			|| spec.pOutlineTint != m_spec.pOutlineTint || spec.pHubTint != m_spec.pHubTint || spec.pBackTint != m_spec.pBackTint)
			return false;

		for (int i = 0; i < spec.nSlices; i++)
			if (spec.pSlices[i].color != m_slices[i].color || spec.pSlices[i].pTint != m_slices[i].pTint)
				return false;

		return true;
	}

	//____ _isSameEdges() ________________________________________________________
	// The same ring but for its colors, each of which is drawn or not as it was.

	bool EdgemapRing::_isSameEdges( const RingSpec& spec ) const
	{
		if (spec.rect != m_spec.rect || spec.thickness != m_spec.thickness || spec.outline != m_spec.outline || spec.start != m_spec.start
			|| spec.nSlices != m_spec.nSlices || spec.bSquare != m_spec.bSquare
			|| spec.outlineColor.isUndefined() != m_spec.outlineColor.isUndefined()
			|| spec.hubColor.isUndefined() != m_spec.hubColor.isUndefined()
			|| spec.backColor.isUndefined() != m_spec.backColor.isUndefined())
			return false;

		for (int i = 0; i < spec.nSlices; i++)
			if (spec.pSlices[i].size != m_slices[i].size || spec.pSlices[i].color.isUndefined() != m_slices[i].color.isUndefined())
				return false;

		return true;
	}

	//____ _intervalAt() _______________________________________________________
	// The slice or gap a number of turns from start.

	int EdgemapRing::_intervalAt( double turns ) const
	{
		int interval = 0;

		while (interval < int(m_intervals.size()) - 1 && turns >= m_intervals[interval].end)
			interval++;

		return interval;
	}

	//____ _prepare() ____________________________________________________________

	void EdgemapRing::_prepare( const RingSpec& spec )
	{
		// Keep a copy. Its Tints are kept by EdgemapShape.

		m_slices.assign(spec.pSlices, spec.pSlices + spec.nSlices);

		m_spec = spec;
		m_spec.pSlices = m_slices.data();

		// Geometry, from spx to pixels, as ReferenceBackend draws a ring.

		const RectSPX& rect = spec.rect;

		m_left = rect.x / 64.0;
		m_top = rect.y / 64.0;
		m_right = (int64_t(rect.x) + rect.w) / 64.0;
		m_bottom = (int64_t(rect.y) + rect.h) / 64.0;

		m_centerX = (m_left + m_right) / 2;
		m_centerY = (m_top + m_bottom) / 2;

		double outerRadius = std::max(std::min(m_right - m_left, m_bottom - m_top) / 2, 0.0);
		double thickness = spec.thickness / 64.0;

		bool bHole = thickness > 0 && thickness < outerRadius;
		double holeRadius = bHole ? outerRadius - thickness : 0.0;
		double outline = std::clamp(std::max(spec.outline, 0) / 64.0, 0.0, bHole ? thickness / 2 : outerRadius);

		m_radius[0] = outerRadius;
		m_radius[1] = outerRadius - outline;
		m_radius[2] = bHole ? holeRadius + outline : 0.0;
		m_radius[3] = holeRadius;

		m_bSquare = spec.bSquare;
		m_insetLeft = m_left + outline;
		m_insetTop = m_top + outline;
		m_insetRight = m_right - outline;
		m_insetBottom = m_bottom - outline;

		double sliceRadius = m_bSquare ? std::min(m_centerX - m_insetLeft, m_centerY - m_insetTop) : m_radius[1];
		m_bSlices = sliceRadius > m_radius[2];

		// Angles quantized as Device passes them on, start and sizes in turns. Doubles hold
		// them and their sums exactly.

		const double fullTurn = double(Backend::c_shapeFullTurn);

		float start = std::isfinite(spec.start) ? spec.start - std::floor(spec.start) : 0.f;
		const double startTurns = (uint32_t(double(start) * fullTurn) % Backend::c_shapeFullTurn) / fullTurn;		// Clockwise from 12 o'clock.

		// Colors: back, outline, hub and slices. What is between slices has the back color.

		m_colors.clear();
		m_colors.push_back(spec.backColor);
		m_colors.push_back(spec.outlineColor);
		m_colors.push_back(spec.hubColor);

		m_tints.clear();
		m_tints.push_back(spec.pBackTint);
		m_tints.push_back(spec.pOutlineTint);
		m_tints.push_back(spec.pHubTint);

		// Slices and the gap after them, as positions in turns from start, and the line
		// each begins at.

		struct Boundary
		{
			double	dirY;				// Negative if it points up, 0 if it is level.
			double	slope;
		};

		m_intervals.clear();

		std::vector<Boundary> boundaries;

		auto addBoundary = [&](double turns)
		{
			const double dirX = std::sin(turns * 2 * c_pi);
			double dirY = -std::cos(turns * 2 * c_pi);

			if (std::abs(dirY) < 1e-12)
				dirY = 0;							// Level, which a quarter turn doesn't come out as.

			boundaries.push_back({ dirY, dirY != 0 ? dirX / dirY : 0.0 });
		};

		addBoundary(startTurns);

		double end = 0.0;
		for (int i = 0; i < spec.nSlices; i++)
		{
			const RingSlice& slice = spec.pSlices[i];
			m_colors.push_back(slice.color);
			m_tints.push_back(slice.pTint);

			float size = slice.size > 0.f ? std::min(slice.size, 1.f) : 0.f;		// Also for NaN.
			double turns = uint32_t(double(size) * fullTurn) / fullTurn;

			if (turns <= 0.0 || end >= 1.0)
				continue;

			end = std::min(end + turns, 1.0);
			m_intervals.push_back({ end, 3 + i });

			if (end < 1.0)
				addBoundary(startTurns + end);
		}

		if (end < 1.0)
			m_intervals.push_back({ 1.0, 0 });

		// The lines a row meets, from left to right: those pointing up for a row above the
		// center, met clockwise from 9 o'clock, where an interval ends at the line the next
		// begins at. Those pointing down for a row below it, met the other way around. The
		// interval a row begins in is the one a step of the angle past 9 o'clock, or before it.

		auto fromStart = [&](double turns) { const double at = turns - startTurns; return at < 0 ? at + 1 : at; };

		const int nIntervals = int(m_intervals.size());			// Each begins at the boundary with its number.

		m_above.lines.clear();
		m_below.lines.clear();

		int interval = _intervalAt(fromStart(0.75));

		for (int i = 0; i < nIntervals && nIntervals > 1; i++)
		{
			const int next = interval + 1 == nIntervals ? 0 : interval + 1;

			if (boundaries[next].dirY >= 0)
				break;

			m_above.lines.push_back({ boundaries[next].slope, m_intervals[interval].color });
			interval = next;
		}

		m_above.lastColor = m_intervals[interval].color;

		interval = _intervalAt(fromStart(0.75 - 1 / fullTurn));

		for (int i = 0; i < nIntervals && nIntervals > 1; i++)
		{
			if (boundaries[interval].dirY <= 0)
				break;

			m_below.lines.push_back({ boundaries[interval].slope, m_intervals[interval].color });
			interval = interval == 0 ? nIntervals - 1 : interval - 1;
		}

		m_below.lastColor = m_intervals[interval].color;

		// The pixels it may have anything in: its rect if that is its edge or has a color
		// around the circle, otherwise the circle.

		if (m_bSquare || !spec.backColor.isUndefined())
		{
			m_area.x = int(std::floor(m_left));
			m_area.y = int(std::floor(m_top));
			m_area.w = int(std::ceil(m_right)) - m_area.x;
			m_area.h = int(std::ceil(m_bottom)) - m_area.y;
		}
		else
		{
			m_area.x = int(std::floor(m_centerX - outerRadius));
			m_area.y = int(std::floor(m_centerY - outerRadius));
			m_area.w = int(std::ceil(m_centerX + outerRadius)) - m_area.x;
			m_area.h = int(std::ceil(m_centerY + outerRadius)) - m_area.y;
		}
	}

	//____ _regions() ____________________________________________________________
	/*
		Regions along a row, see EdgemapShape. From the left: nothing, back, outline, slices,
		inner outline, hub, and the same back out to the right. All of them are given for
		every row through the rect, without width where the row doesn't reach them, such as
		the hub in a row above it.

		The slices of a row are those met going around the center from 9 o'clock to
		3 o'clock, above it or below it. Each ends where the row crosses the line to the next,
		or where the room for slices begins or ends if the line is outside it, which is what
		makes a slice that the row doesn't reach have no width. Its end turns sharply where
		the line enters or leaves the room, which is told.

		Events are the level edges, the top and bottom of each circle, and the center, where
		rows turn from the slices above it to those below.
	*/

	void EdgemapRing::_regions( double y, std::vector<Region>& regions ) const
	{
		if (y < m_top || y >= m_bottom)
		{
			regions.clear();
			return;
		}

		const double areaLeft = m_area.x;

		double down = y - m_centerY;

		if (down == 0)
			down = c_pastCenter;				// The middle of the 64th of a row that the center is in, which is of neither half.

		auto halfWidth = [&](int radius)
		{
			const double r = m_radius[radius];
			return std::abs(down) < r ? std::sqrt(r * r - down * down) : 0.0;
		};

		// Where the outline is entered and left, and what is inside it.

		double outerLeft = m_left, outerRight = m_right;
		double innerLeft = m_centerX, innerRight = m_centerX;

		if (m_bSquare)
		{
			if (y >= m_insetTop && y < m_insetBottom)
			{
				innerLeft = m_insetLeft;
				innerRight = m_insetRight;
			}
		}
		else
		{
			const double outer = halfWidth(0), inner = halfWidth(1);

			outerLeft = m_centerX - outer;
			outerRight = m_centerX + outer;
			innerLeft = m_centerX - inner;
			innerRight = m_centerX + inner;
		}

		const double innerOutline = halfWidth(2), hub = halfWidth(3);

		const Lines& met = down < 0 ? m_above : m_below;

		// Written straight into the vector, which mostly is as large as it is to be.

		regions.resize(9 + (m_bSlices ? 2 * (met.lines.size() + 1) : 0));

		Region * pRegion = regions.data();

		enum Turns { RoomBegin, Line, RoomEnd };		// What the end of a slice follows: a turn from one to the next.

		auto add = [&](int color, double x, int turns = 0) { *pRegion++ = { color, turns, x - areaLeft }; };

		// The slices of the row between two positions.

		auto slices = [&](double from, double to)
		{
			for (const auto& line : met.lines)
			{
				const double x = m_centerX + down * line.slope;

				if (x <= from)
					add(line.color, from, RoomBegin);
				else if (x >= to)
					add(line.color, to, RoomEnd);
				else
					add(line.color, x, Line);
			}

			add(met.lastColor, to);
		};

		add(-1, m_left);
		add(0, outerLeft);
		add(1, innerLeft);

		if (m_bSlices)
			slices(innerLeft, m_centerX - innerOutline);

		add(1, m_centerX - hub);
		add(2, m_centerX + hub);
		add(1, m_centerX + innerOutline);

		if (m_bSlices)
			slices(m_centerX + innerOutline, innerRight);

		add(1, outerRight);
		add(0, m_right);
		add(-1, m_right);						// Ends at the side of the area, see EdgemapShape.
	}
}
