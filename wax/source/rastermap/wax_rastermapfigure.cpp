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
#include <wax_rastermapfigure.h>
#include <wax_rastermapoutline.h>
#include <wax_base.h>

#include <algorithm>

namespace wax
{

	const TypeInfo RastermapFigure::TYPEINFO = { "RastermapFigure", &Object::TYPEINFO };

	//____ create() ____________________________________________________________

	RastermapFigure_p RastermapFigure::create(const Blueprint& blueprint)
	{
		return RastermapFigure_p(new RastermapFigure(blueprint));
	}

	//____ constructor _________________________________________________________

	RastermapFigure::RastermapFigure(const Blueprint& bp)
	{
		m_tolerance = std::max(bp.tolerance, spx(0));
		m_pFactory = bp.factory;

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		m_pOutline = new RastermapOutline();
		m_pOutliner = new PolylineOutliner();
	}

	//____ destructor __________________________________________________________

	RastermapFigure::~RastermapFigure()
	{
		delete m_pOutline;
		delete m_pOutliner;
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& RastermapFigure::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ clear() ____________________________________________________________

	void RastermapFigure::clear()
	{
		m_shapes.clear();
		m_parts.clear();
		m_points.clear();
		m_bOpenShape = false;
		m_bDirty = true;
	}

	//____ beginShape() _______________________________________________________

	void RastermapFigure::beginShape(Color color, bool bEvenOdd)
	{
		m_shapes.push_back({ color, bEvenOdd, int(m_parts.size()), 0 });
		m_bOpenShape = true;
		m_bDirty = true;
	}

	//____ addOutline() _______________________________________________________

	void RastermapFigure::addOutline(int nPoints, const CoordSPX* pPoints)
	{
		if (!m_bOpenShape || nPoints < 3 || !pPoints)
			return;

		m_parts.push_back({ Part::Outline, int(m_points.size()), nPoints, 0, LineCaps(), false });
		m_points.insert(m_points.end(), pPoints, pPoints + nPoints);
		m_shapes.back().nParts++;
	}

	//____ addEllipseOutline() ________________________________________________

	void RastermapFigure::addEllipseOutline(const RectSPX& rect, bool bReversed)
	{
		if (!m_bOpenShape || rect.w <= 0 || rect.h <= 0)
			return;

		m_parts.push_back({ Part::Ellipse, int(m_points.size()), 2, 0, LineCaps(), bReversed });
		m_points.push_back(rect.pos());
		m_points.push_back({ rect.w, rect.h });
		m_shapes.back().nParts++;
	}

	//____ endShape() _________________________________________________________

	void RastermapFigure::endShape()
	{
		m_bOpenShape = false;
	}

	//____ addPolygon() _______________________________________________________

	void RastermapFigure::addPolygon(int nPoints, const CoordSPX* pPoints, Color color, bool bEvenOdd)
	{
		beginShape(color, bEvenOdd);
		addOutline(nPoints, pPoints);
		endShape();
	}

	//____ addRect() __________________________________________________________

	void RastermapFigure::addRect(const RectSPX& rect, Color color)
	{
		const CoordSPX points[4] = { { rect.x, rect.y }, { rect.x + rect.w, rect.y }, { rect.x + rect.w, rect.y + rect.h }, { rect.x, rect.y + rect.h } };
		addPolygon(4, points, color);
	}

	//____ addEllipse() _______________________________________________________

	void RastermapFigure::addEllipse(const RectSPX& rect, Color color)
	{
		beginShape(color);
		addEllipseOutline(rect);
		endShape();
	}

	//____ addRing() __________________________________________________________

	void RastermapFigure::addRing(const RectSPX& rect, spx thickness, Color color)
	{
		beginShape(color);
		addEllipseOutline(rect);

		if (thickness > 0)
			addEllipseOutline({ rect.x + thickness, rect.y + thickness, rect.w - thickness * 2, rect.h - thickness * 2 }, true);

		endShape();
	}

	//____ addPolyline() ______________________________________________________

	void RastermapFigure::addPolyline(int nPoints, const CoordSPX* pPoints, spx thickness, Color color, LineCaps caps)
	{
		beginShape(color);

		const int first = int(m_points.size());

		for (int i = 0; i < nPoints; i++)
			if (i == 0 || pPoints[i] != pPoints[i - 1])
				m_points.push_back(pPoints[i]);

		m_parts.push_back({ Part::Polyline, first, int(m_points.size()) - first, thickness, caps, false });
		m_shapes.back().nParts++;

		endShape();
	}

	//____ draw() _____________________________________________________________

	void RastermapFigure::draw(Device* pDevice, CoordSPX dest)
	{
		generate();

		if (m_pRastermap)
			pDevice->drawRastermap(dest + m_offset, m_pRastermap);
	}

	//____ generate() _________________________________________________________
	/*
		The outlines of all shapes into a RastermapOutline, which writes the rastermap. The
		colors of the shapes become the colors of the rastermap, each once.
	*/

	void RastermapFigure::generate()
	{
		if (!m_bDirty)
			return;

		m_bDirty = false;

		RastermapOutline& outline = *m_pOutline;
		outline.clear();

		const int nShapes = int(m_shapes.size());
		const int sagitta = std::max(int(m_tolerance) / 2, 1);

		m_shapeColors.resize(nShapes);
		m_shapeEvenOdd.resize(nShapes);
		m_colors.clear();

		bool bTooManyColors = false;

		for (int s = 0; s < nShapes; s++)
		{
			const Shape& shape = m_shapes[s];

			// Color of the shape in the rastermap.

			int color = int(std::find(m_colors.begin(), m_colors.end(), shape.color) - m_colors.begin());

			if (color == int(m_colors.size()))
			{
				if (color < Rastermap::maxColors())
					m_colors.push_back(shape.color);
				else
				{
					color--;
					bTooManyColors = true;
				}
			}

			m_shapeColors[s] = uint8_t(color + 1);
			m_shapeEvenOdd[s] = shape.bEvenOdd;

			for (int i = shape.firstPart; i < shape.firstPart + shape.nParts; i++)
			{
				const PartEntry& part = m_parts[i];
				const CoordSPX* pPoints = m_points.data() + part.firstPoint;

				if (part.type == Part::Outline)
				{
					m_outlineX.resize(part.nPoints);
					m_outlineY.resize(part.nPoints);

					for (int k = 0; k < part.nPoints; k++)
					{
						m_outlineX[k] = pPoints[k].x;
						m_outlineY[k] = pPoints[k].y;
					}

					outline.addContour(m_outlineX.data(), m_outlineY.data(), part.nPoints, s);
				}
				else if (part.type == Part::Ellipse)
				{
					// Radii in half spx would be exact, whole ones leave the ellipse of a rect of
					// odd size half an spx short.

					const int64_t w = pPoints[1].x, h = pPoints[1].y;
					outline.addEllipse(pPoints[0].x + w / 2, pPoints[0].y + h / 2, w / 2, h / 2, sagitta, part.bReversed, s);
				}
				else if (part.nPoints >= 2 && m_pOutliner->make(part.nPoints, pPoints, part.thickness, part.caps))
					outline.addContour(m_pOutliner->x(), m_pOutliner->y(), m_pOutliner->nbPoints(), s);
			}
		}

		if (bTooManyColors)
			Base::throwError(ErrorLevel::Warning, ErrorCode::InvalidParam, "RastermapFigure has more colors than Rastermap::maxColors(), the last ones are drawn in one of the others.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);

		if (!outline.prepare())
		{
			m_pRastermap = nullptr;
			return;
		}

		// The pixels the outlines touch.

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
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Figure is wider than Rastermap::maxWidth().",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);

			m_pRastermap = nullptr;
			return;
		}

		const SizeI size = { int(right - left), int(bottom - top) };
		const int nColors = int(m_colors.size());

		if (!m_pRastermap || m_pRastermap->pixelSize() != size || m_pRastermap->nbColors() != nColors || m_pRastermap->refcount() > 1)
		{
			// Made by the factory given, or the default one, as a backend only draws the
			// rastermaps of its own factory.

			RastermapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultRastermapFactory();

			m_pRastermap = pFactory ? pFactory->createRastermap(WAXBP(Rastermap, _.size = size, _.colors = nColors)) : nullptr;

			if (!m_pRastermap)
			{
				Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "RastermapFigure has no rastermap factory to make its rastermap with: none in its blueprint and no default one in Base, or the factory failed.",
					this, &TYPEINFO, __func__, __FILE__, __LINE__);
				return;
			}
		}

		m_pRastermap->setColors(0, nColors, m_colors.data());
		m_offset = { spx(left * 64), spx(top * 64) };

		outline.write(m_pRastermap, left, top, m_tolerance, nShapes, m_shapeColors.data(), m_shapeEvenOdd.data());
	}
}
