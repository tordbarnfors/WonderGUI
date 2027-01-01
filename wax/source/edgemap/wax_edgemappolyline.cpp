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
#include <wax_edgemappolyline.h>
#include <wax_edgemapoutline.h>
#include <wax_base.h>

#include <algorithm>

namespace wax
{

	const TypeInfo EdgemapPolyline::TYPEINFO = { "EdgemapPolyline", &Object::TYPEINFO };

	//____ EdgemapPolyline::Outline _________________________________________

	class EdgemapPolyline::Outline
	{
	public:
		PolylineOutliner	outliner;
		EdgemapOutline	outline;
	};

	//____ create() ____________________________________________________________

	EdgemapPolyline_p EdgemapPolyline::create(const Blueprint& blueprint)
	{
		return EdgemapPolyline_p(new EdgemapPolyline(blueprint));
	}

	//____ constructor _________________________________________________________

	EdgemapPolyline::EdgemapPolyline(const Blueprint& bp)
	{
		m_color = bp.color;
		m_thickness = bp.thickness;
		m_caps = bp.caps;
		m_tolerance = std::max(bp.tolerance, spx(0));
		m_pFactory = bp.factory;
		m_axis = bp.axis;

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		m_pOutline = new Outline();
	}

	//____ destructor __________________________________________________________

	EdgemapPolyline::~EdgemapPolyline()
	{
		delete m_pOutline;
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& EdgemapPolyline::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setColor() _________________________________________________________
	// Set in the edgemap right away, unless something else holds it too.

	void EdgemapPolyline::setColor(Color color)
	{
		if (color == m_color)
			return;

		m_color = color;

		if (m_pEdgemap && m_pEdgemap->refcount() == 1)
			m_pEdgemap->setColor(0, color);
		else
			m_bDirty = true;
	}

	//____ setThickness() _____________________________________________________

	void EdgemapPolyline::setThickness(spx thickness)
	{
		if (thickness != m_thickness)
		{
			m_thickness = thickness;
			m_bDirty = true;
		}
	}

	//____ setCaps() __________________________________________________________

	void EdgemapPolyline::setCaps(LineCaps caps)
	{
		m_caps = caps;
		m_bDirty = true;
	}

	//____ setTolerance() _____________________________________________________

	void EdgemapPolyline::setTolerance(spx tolerance)
	{
		tolerance = std::max(tolerance, spx(0));

		if (tolerance != m_tolerance)
		{
			m_tolerance = tolerance;
			m_bDirty = true;
		}
	}

	//____ setPoints() ________________________________________________________

	void EdgemapPolyline::setPoints(int nPoints, const CoordSPX* pPoints)
	{
		m_points.clear();

		for (int i = 0; i < nPoints; i++)
			if (i == 0 || pPoints[i] != pPoints[i - 1])
				m_points.push_back(pPoints[i]);

		m_bDirty = true;
	}

	//____ draw() _____________________________________________________________

	void EdgemapPolyline::draw(Device* pDevice, CoordSPX dest)
	{
		generate();

		if (m_pEdgemap)
			pDevice->drawEdgemap(dest + m_offset, m_pEdgemap);
	}
	//____ generate() _________________________________________________________
	// The outline of the polyline, as the one shape of an EdgemapOutline.

	void EdgemapPolyline::generate()
	{
		if (!m_bDirty)
			return;

		m_bDirty = false;

		PolylineOutliner& outliner = m_pOutline->outliner;
		EdgemapOutline& outline = m_pOutline->outline;

		const bool bAny = m_points.size() >= 2 && outliner.make(int(m_points.size()), m_points.data(), m_thickness, m_caps);

		auto addOutline = [&](Axis axis)
		{
			outline.clear(axis);

			if (bAny)
				outline.addContour(outliner.x(), outliner.y(), outliner.nbPoints(), 0);
		};

		// For the axis asked for, or the one that is best, see EdgemapFigure::generate().

		const Axis axis = m_axis != Axis::Undefined ? m_axis : m_pEdgemap ? m_pEdgemap->axis() : Axis::X;

		addOutline(axis);

		const Axis mapAxis = m_axis != Axis::Undefined ? axis : outline.preferredAxis();

		if (mapAxis != axis)
			addOutline(mapAxis);

		if (!outline.prepare())
		{
			m_pEdgemap = nullptr;
			return;
		}

		// The pixels the outline touches.

		const int64_t limit = int64_t(1) << 24;

		const int64_t left = std::max(outline.bounds()[0] >> 6, -limit);
		const int64_t top = std::max(outline.bounds()[1] >> 6, -limit);
		const int64_t right = std::min((outline.bounds()[2] + 63) >> 6, limit);
		const int64_t bottom = std::min((outline.bounds()[3] + 63) >> 6, limit);

		if (right <= left || bottom <= top)
		{
			m_pEdgemap = nullptr;
			return;
		}

		if ((mapAxis == Axis::Y ? bottom - top : right - left) > Edgemap::maxWidth())
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Rows of the edgemap of a polyline would be longer than Edgemap::maxWidth().",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);

			m_pEdgemap = nullptr;
			return;
		}

		const SizeI size = { int(right - left), int(bottom - top) };

		if (!m_pEdgemap || m_pEdgemap->pixelSize() != size || m_pEdgemap->axis() != mapAxis || m_pEdgemap->refcount() > 1)
		{
			// Made by the factory given, or the default one, as a backend only draws the
			// edgemaps of its own factory.

			EdgemapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultEdgemapFactory();

			m_pEdgemap = pFactory ? pFactory->createEdgemap(WAXBP(Edgemap, _.axis = mapAxis, _.size = size)) : nullptr;

			if (!m_pEdgemap)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "EdgemapPolyline has no edgemap factory to make its edgemap with: none in its blueprint and no default one in Base, or the factory failed.",
					this, &TYPEINFO, __func__, __FILE__, __LINE__);
				return;
			}
		}

		m_pEdgemap->setColor(0, m_color);
		m_offset = { spx(left * 64), spx(top * 64) };

		const uint8_t color = 1, evenOdd = 0;
		outline.write(m_pEdgemap, left, top, m_tolerance, 1, &color, &evenOdd);
	}
}
