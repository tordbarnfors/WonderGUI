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
#include <wax_rastermappolyline.h>
#include <wax_rastermapoutline.h>
#include <wax_base.h>

#include <algorithm>

namespace wax
{

	const TypeInfo RastermapPolyline::TYPEINFO = { "RastermapPolyline", &Object::TYPEINFO };

	//____ RastermapPolyline::Outline _________________________________________

	class RastermapPolyline::Outline
	{
	public:
		PolylineOutliner	outliner;
		RastermapOutline	outline;
	};

	//____ create() ____________________________________________________________

	RastermapPolyline_p RastermapPolyline::create(const Blueprint& blueprint)
	{
		return RastermapPolyline_p(new RastermapPolyline(blueprint));
	}

	//____ constructor _________________________________________________________

	RastermapPolyline::RastermapPolyline(const Blueprint& bp)
	{
		m_color = bp.color;
		m_thickness = bp.thickness;
		m_caps = bp.caps;
		m_tolerance = std::max(bp.tolerance, spx(0));
		m_pFactory = bp.factory;

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		m_pOutline = new Outline();
	}

	//____ destructor __________________________________________________________

	RastermapPolyline::~RastermapPolyline()
	{
		delete m_pOutline;
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& RastermapPolyline::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setColor() _________________________________________________________
	// Set in the rastermap right away, unless something else holds it too.

	void RastermapPolyline::setColor(Color color)
	{
		if (color == m_color)
			return;

		m_color = color;

		if (m_pRastermap && m_pRastermap->refcount() == 1)
			m_pRastermap->setColor(0, color);
		else
			m_bDirty = true;
	}

	//____ setThickness() _____________________________________________________

	void RastermapPolyline::setThickness(spx thickness)
	{
		if (thickness != m_thickness)
		{
			m_thickness = thickness;
			m_bDirty = true;
		}
	}

	//____ setCaps() __________________________________________________________

	void RastermapPolyline::setCaps(LineCaps caps)
	{
		m_caps = caps;
		m_bDirty = true;
	}

	//____ setTolerance() _____________________________________________________

	void RastermapPolyline::setTolerance(spx tolerance)
	{
		tolerance = std::max(tolerance, spx(0));

		if (tolerance != m_tolerance)
		{
			m_tolerance = tolerance;
			m_bDirty = true;
		}
	}

	//____ setPoints() ________________________________________________________

	void RastermapPolyline::setPoints(int nPoints, const CoordSPX* pPoints)
	{
		m_points.clear();

		for (int i = 0; i < nPoints; i++)
			if (i == 0 || pPoints[i] != pPoints[i - 1])
				m_points.push_back(pPoints[i]);

		m_bDirty = true;
	}

	//____ draw() _____________________________________________________________

	void RastermapPolyline::draw(Device* pDevice, CoordSPX dest)
	{
		generate();

		if (m_pRastermap)
			pDevice->drawRastermap(dest + m_offset, m_pRastermap);
	}
	//____ generate() _________________________________________________________
	// The outline of the polyline, as the one shape of a RastermapOutline.

	void RastermapPolyline::generate()
	{
		if (!m_bDirty)
			return;

		m_bDirty = false;

		PolylineOutliner& outliner = m_pOutline->outliner;
		RastermapOutline& outline = m_pOutline->outline;

		outline.clear();

		if (m_points.size() >= 2 && outliner.make(int(m_points.size()), m_points.data(), m_thickness, m_caps))
			outline.addContour(outliner.x(), outliner.y(), outliner.nbPoints(), 0);

		if (!outline.prepare())
		{
			m_pRastermap = nullptr;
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
			m_pRastermap = nullptr;
			return;
		}

		if (right - left > Rastermap::maxWidth())
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Polyline is wider than Rastermap::maxWidth().",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);

			m_pRastermap = nullptr;
			return;
		}

		const SizeI size = { int(right - left), int(bottom - top) };

		if (!m_pRastermap || m_pRastermap->pixelSize() != size || m_pRastermap->refcount() > 1)
		{
			// Made by the factory given, or the default one, as a backend only draws the
			// rastermaps of its own factory.

			RastermapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultRastermapFactory();

			m_pRastermap = pFactory ? pFactory->createRastermap(WAXBP(Rastermap, _.size = size)) : nullptr;

			if (!m_pRastermap)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "RastermapPolyline has no rastermap factory to make its rastermap with: none in its blueprint and no default one in Base, or the factory failed.",
					this, &TYPEINFO, __func__, __FILE__, __LINE__);
				return;
			}
		}

		m_pRastermap->setColor(0, m_color);
		m_offset = { spx(left * 64), spx(top * 64) };

		const uint8_t color = 1, evenOdd = 0;
		outline.write(m_pRastermap, left, top, m_tolerance, 1, &color, &evenOdd);
	}
}
