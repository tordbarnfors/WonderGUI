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
#ifndef	WAX_RASTERMAPPOLYLINE_DOT_H
#define	WAX_RASTERMAPPOLYLINE_DOT_H
#pragma once

#include <wax_rastermap.h>
#include <wax_device.h>

#include <vector>

namespace wax
{

	class RastermapPolyline;
	typedef	StrongPtr<RastermapPolyline>	RastermapPolyline_p;
	typedef	WeakPtr<RastermapPolyline>		RastermapPolyline_wp;

	//____ RastermapPolyline __________________________________________________
	/**
	 * @brief A polyline made into a rastermap.
	 *
	 * A polyline is a line through a number of points, with the same thickness all the way.
	 * Its segments, the lines from one point to the next, each end flat at the points in
	 * between and are joined there by a round join: where the polyline turns, the wedge left
	 * open between the ends of the two segments on the outside of the turn is filled by that
	 * part of a disc around the point, with the diameter of the thickness. The ends of the
	 * polyline get the caps, see LineCap. LineCap::None is cut along the minor axis of the
	 * first or last segment through the endpoint. A Vertical end on a first or last segment
	 * with no horizontal extent, or a Horizontal end on one with no vertical extent, leaves
	 * nothing to draw, and an end is only cut out of its own segment.
	 *
	 * The polyline is one figure in one color: a pixel is blended once, with the part of it
	 * the polyline covers, also where it crosses itself.
	 *
	 * Points are in spx from an origin of your choice, placed with subpixel precision. The
	 * rastermap covers the pixels the polyline touches, and offset() tells where its top-left
	 * corner is from the origin. draw() draws it with the origin at a position on the canvas,
	 * which is rounded to whole pixels.
	 *
	 * Points, thickness, caps and tolerance reach the rastermap when generate() is called,
	 * which draw() does first. It writes the rastermap again, or makes a new one if its size
	 * in pixels has changed or it is held elsewhere, such as by a draw that isn't rendered
	 * yet. The color is just set in the rastermap.
	 *
	 * Curved edges, of round joins and caps, are followed by straight edges through bands of
	 * the rows, see Rastermap. tolerance is the most an edge may stray from the outline before
	 * a row is divided into more bands for it.
	 */

	class RastermapPolyline : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			LineCaps		caps;
			Color			color = Color::Black;
			Finalizer_p		finalizer = nullptr;
			spx				thickness = 64;
			spx				tolerance = 4;				// 1/16 pixel.
		};

		//.____ Creation __________________________________________________________

		static RastermapPolyline_p	create() { return create(Blueprint()); }
		static RastermapPolyline_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Appearance _______________________________________________

		void		setColor(Color color);
		Color		color() const { return m_color; }

		void		setThickness(spx thickness);
		spx			thickness() const { return m_thickness; }

		void		setCaps(LineCaps caps);
		LineCaps	caps() const { return m_caps; }

		void		setTolerance(spx tolerance);
		spx			tolerance() const { return m_tolerance; }

		//.____ Content __________________________________________________

		void		setPoints(int nPoints, const CoordSPX* pPoints);	// Points the same as the one before them are left out.
		int			nbPoints() const { return int(m_points.size()); }

		void		generate();											// Updates the rastermap with all changes since the last generate().

		Rastermap_p	rastermap() const { return m_pRastermap; }			// As of the last generate(), null if there is nothing to draw.
		CoordSPX	offset() const { return m_offset; }					// Of its top-left corner from the origin of the points, whole pixels.

		//.____ Rendering ________________________________________________

		void		draw(Device* pDevice, CoordSPX dest);

	protected:

		RastermapPolyline(const Blueprint& bp);
		virtual ~RastermapPolyline();

		class Outline;

		void	_emitBands(int64_t ya, int64_t yb, int nEdges, int64_t originX);

		Color					m_color;
		spx						m_thickness;
		LineCaps				m_caps;
		spx						m_tolerance;

		std::vector<CoordSPX>	m_points;
		bool					m_bDirty = true;

		Rastermap_p				m_pRastermap;
		CoordSPX				m_offset;

		Outline*				m_pOutline = nullptr;			// Kept between calls for its buffers.
		std::vector<int>		m_bandChains;					// Chains that are the edges of a band...
		std::vector<int>		m_bandColors;					// ...and the color right of each.
		std::vector<int64_t>	m_bandTop;
		std::vector<int64_t>	m_bandBottom;
	};
}

#endif //WAX_RASTERMAPPOLYLINE_DOT_H
