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
#include <wax_edgemapbox.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cmath>

namespace wax
{
	const TypeInfo EdgemapBox::TYPEINFO = { "EdgemapBox", &EdgemapShape::TYPEINFO };

	//____ create() ______________________________________________________________

	EdgemapBox_p EdgemapBox::create( const Blueprint& blueprint, const RoundedBoxSpec& spec )
	{
		EdgemapBox_p p( new EdgemapBox(blueprint) );

		if (!p->_setSpec(spec) || !p->_write())
			return nullptr;

		return p;
	}

	//____ constructor ___________________________________________________________

	EdgemapBox::EdgemapBox( const Blueprint& bp ) : m_pFactory(_factoryOrDefault(bp.factory)), m_tolerance(bp.tolerance)
	{
		if (bp.finalizer)
			setFinalizer(bp.finalizer);
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& EdgemapBox::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ update() ______________________________________________________________
	/**
	 * @brief Change the box.
	 *
	 * The change reaches the edgemap when generated, see EdgemapShape. If only colors have
	 * changed, only they are set. Otherwise the edgemap is written anew.
	 *
	 * @return False if the box is too wide for an edgemap, in which case it is left as it was.
	 */

	bool EdgemapBox::update( const RoundedBoxSpec& spec )
	{
		return _setSpec(spec);
	}

	//____ Box::span() ___________________________________________________________

	void EdgemapBox::Box::span( double y, double& outLeft, double& outRight ) const
	{
		outLeft = left;
		outRight = right;

		for (int corner = 0; corner < 4; corner++)
		{
			double cy = centerY(corner);
			bool bBeyondY = (corner == 0 || corner == 1) ? y < cy : y > cy;
			double r = radius[corner];

			if (!bBeyondY || r <= 0)
				continue;

			double dy = y - cy;
			double width = std::abs(dy) < r ? std::sqrt(r * r - dy * dy) : 0.0;

			if (corner == 0 || corner == 3)
				outLeft = std::max(outLeft, centerX(corner) - width);
			else
				outRight = std::min(outRight, centerX(corner) + width);
		}

		if (outLeft > outRight)
			outLeft = outRight = (outLeft + outRight) / 2;
	}

	//____ _isSameGeometry() _____________________________________________________

	bool EdgemapBox::_isSameGeometry( const RoundedBoxSpec& spec ) const
	{
		if (spec.rect != m_spec.rect)
			return false;

		for (int i = 0; i < 4; i++)
			if (spec.radius[i] != m_spec.radius[i])
				return false;

		return spec.outline.top == m_spec.outline.top && spec.outline.right == m_spec.outline.right
			&& spec.outline.bottom == m_spec.outline.bottom && spec.outline.left == m_spec.outline.left;
	}

	//____ _isSameSpec() _________________________________________________________

	bool EdgemapBox::_isSameSpec( const RoundedBoxSpec& spec ) const
	{
		return _isSameGeometry(spec) && spec.fillColor == m_spec.fillColor && spec.outlineColor == m_spec.outlineColor
			&& spec.pFillTint == m_spec.pFillTint && spec.pOutlineTint == m_spec.pOutlineTint;
	}

	//____ _setSpec() ____________________________________________________________

	bool EdgemapBox::_setSpec( const RoundedBoxSpec& spec )
	{
		if (m_bHasSpec && _isSameSpec(spec))
			return true;

		const RectSPX& rect = spec.rect;

		if (rect.w > Edgemap::maxWidth() * 64)
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Box is too wide for an edgemap.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		// The same edges if only colors differ, and each is drawn or not as it was.

		const bool bSameEdges = m_bHasSpec && _isSameGeometry(spec)
			&& spec.fillColor.isUndefined() == m_spec.fillColor.isUndefined()
			&& spec.outlineColor.isUndefined() == m_spec.outlineColor.isUndefined();

		m_bHasSpec = true;
		m_spec = spec;								// Its Tints are kept by EdgemapShape.

		// Geometry, from spx to pixels, as ReferenceBackend draws a rounded box.

		spx radius[4] = { spec.radius[0], spec.radius[1], spec.radius[2], spec.radius[3] };
		Util::clampCornerRadii(rect.size(), radius);

		BorderSPX outline = { std::max(spec.outline.top, 0), std::max(spec.outline.right, 0),
							  std::max(spec.outline.bottom, 0), std::max(spec.outline.left, 0) };

		spx innerRadius[4];
		Util::innerCornerRadii(radius, outline, innerRadius);

		m_outer.left = rect.x / 64.0;
		m_outer.top = rect.y / 64.0;
		m_outer.right = (int64_t(rect.x) + rect.w) / 64.0;
		m_outer.bottom = (int64_t(rect.y) + rect.h) / 64.0;

		m_inner.left = m_outer.left + outline.left / 64.0;
		m_inner.top = m_outer.top + outline.top / 64.0;
		m_inner.right = m_outer.right - outline.right / 64.0;
		m_inner.bottom = m_outer.bottom - outline.bottom / 64.0;

		for (int i = 0; i < 4; i++)
		{
			m_outer.radius[i] = radius[i] / 64.0;
			m_inner.radius[i] = innerRadius[i] / 64.0;
		}

		m_bOutline = (outline.top | outline.right | outline.bottom | outline.left) != 0;

		m_bInside = rect.w - outline.left - outline.right > 0 && rect.h - outline.top - outline.bottom > 0;

		// Fill and outline. One the box has nothing of is not to take a color of the edgemap.

		const Color colors[2] = { m_bInside ? spec.fillColor : Color::Undefined, m_bOutline ? spec.outlineColor : Color::Undefined };

		// The pixels it may have anything in.

		RectI area;

		area.x = int(std::floor(m_outer.left));
		area.y = int(std::floor(m_outer.top));
		area.w = int(std::ceil(m_outer.right)) - area.x;
		area.h = int(std::ceil(m_outer.bottom)) - area.y;

		m_areaLeft = area.x;

		// Its level edges.

		const double events[4] = { m_outer.top, m_outer.bottom, m_inner.top, m_inner.bottom };

		Tint * const tints[2] = { spec.pFillTint, spec.pOutlineTint };

		_setShape(area, colors, tints, 2, rect, events, m_bOutline && m_bInside ? 4 : 2, m_pFactory, m_tolerance, bSameEdges);
		return true;
	}

	//____ _regions() ____________________________________________________________
	/*
		Regions along a row, see EdgemapShape: nothing, outline, fill, outline and nothing.
		They are given also where they have no width, such as the fill in a row through the
		outline above it. Events are the level edges.
	*/

	void EdgemapBox::_regions( double y, std::vector<Region>& regions ) const
	{
		if (y < m_outer.top || y >= m_outer.bottom)
		{
			regions.clear();
			return;
		}

		const bool bFill = m_bOutline && m_bInside;			// Otherwise it is all outline, or all fill.

		regions.resize(bFill ? 5 : 3);

		Region * pRegion = regions.data();

		auto add = [&](int color, double x) { *pRegion++ = { color, 0, x - m_areaLeft }; };

		double left, right;
		m_outer.span(y, left, right);

		add(-1, left);

		if (bFill)
		{
			double innerLeft = left, innerRight = left;

			if (y >= m_inner.top && y < m_inner.bottom)
			{
				m_inner.span(y, innerLeft, innerRight);

				innerLeft = std::clamp(innerLeft, left, right);
				innerRight = std::clamp(innerRight, innerLeft, right);
			}

			add(1, innerLeft);
			add(0, innerRight);
		}

		add(m_bOutline ? 1 : 0, right);
		add(-1, right);										// Ends at the side of the area, see EdgemapShape.
	}
}
