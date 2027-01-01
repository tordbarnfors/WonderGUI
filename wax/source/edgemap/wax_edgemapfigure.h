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
#ifndef	WAX_EDGEMAPFIGURE_DOT_H
#define	WAX_EDGEMAPFIGURE_DOT_H
#pragma once

#include <wax_edgemap.h>
#include <wax_edgemapfactory.h>
#include <wax_device.h>

#include <vector>

namespace wax
{

	class EdgemapFigure;
	typedef	StrongPtr<EdgemapFigure>	EdgemapFigure_p;
	typedef	WeakPtr<EdgemapFigure>	EdgemapFigure_wp;

	class EdgemapOutline;
	class PolylineOutliner;

	//____ EdgemapFigure ____________________________________________________
	/**
	 * @brief A figure of shapes in colors, made into an edgemap.
	 *
	 * A figure is a number of shapes: polygons, ellipses, rings, polylines and shapes of
	 * several outlines. Each has a color and lies on top of those added before it, covering
	 * them: a point of the figure has the color of the topmost shape there and nothing of
	 * those under it, also if that color is transparent. So shapes meeting along an edge
	 * leave no gap for the background to show through, and no color is blended with another
	 * of the figure. Pixels are blended once, with the part of them each color covers.
	 *
	 * Positions are in spx from an origin of your choice, placed with subpixel precision.
	 * The edgemap covers the pixels the figure touches, and offset() tells where its
	 * top-left corner is from the origin. draw() draws it with the origin at a position on
	 * the canvas, which is rounded to whole pixels.
	 *
	 * Shapes reach the edgemap when generate() is called, which draw() does first, if
	 * something has changed. The edgemap has a color for each color the shapes have, at
	 * most Edgemap::maxColors() of them.
	 *
	 * Unless Blueprint::axis says which, generate() chooses the axis of the edgemap that is likely
	 * to make it smaller and faster to draw. It looks the same either way.
	 *
	 * Curved edges are followed by straight ones through bands of the rows, see Edgemap.
	 * tolerance is the most an edge may stray from the outline of a shape before a row is
	 * divided into more bands for it, and ellipses are made into polygons within half of it.
	 */

	class EdgemapFigure : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			Axis			axis = Axis::Undefined;		// Axis of the edgemap, see Edgemap. Undefined for the one that is best for the figure.
			EdgemapFactory_p	factory;					// Makes the edgemap. The default edgemap factory of Base if not set.
			Finalizer_p		finalizer = nullptr;
			spx				tolerance = 4;				// 1/16 pixel.
		};

		//.____ Creation __________________________________________________________

		static EdgemapFigure_p	create() { return create(Blueprint()); }
		static EdgemapFigure_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Content __________________________________________________

		void	clear();
		int		nbShapes() const { return int(m_shapes.size()); }

		// What is inside a closed outline through the points. Where the outline goes around
		// a point more than once, the point is inside unless bEvenOdd is set and it goes
		// around it an even number of times.

		void	addPolygon(int nPoints, const CoordSPX* pPoints, Color color, bool bEvenOdd = false);

		void	addRect(const RectSPX& rect, Color color);

		// The ellipse that fills rect, and what is within thickness of its edge.

		void	addEllipse(const RectSPX& rect, Color color);
		void	addRing(const RectSPX& rect, spx thickness, Color color);

		// A line through the points with round joins, as EdgemapPolyline makes.

		void	addPolyline(int nPoints, const CoordSPX* pPoints, spx thickness, Color color, LineCaps caps = LineCap::Round);

		// A shape of several outlines, such as one with holes: what is inside them together,
		// counted as for addPolygon(). An outline going the other way around than the one
		// around it is a hole in it, as is any outline inside another if bEvenOdd is set.

		void	beginShape(Color color, bool bEvenOdd = false);
		void	addOutline(int nPoints, const CoordSPX* pPoints);
		void	addEllipseOutline(const RectSPX& rect, bool bReversed = false);
		void	endShape();

		void		generate();											// Updates the edgemap with all changes since the last generate().

		Edgemap_p	edgemap() const { return m_pEdgemap; }			// As of the last generate(), null if there is nothing to draw.
		CoordSPX	offset() const { return m_offset; }					// Of its top-left corner from the origin, whole pixels.

		//.____ Rendering ________________________________________________

		void		draw(Device* pDevice, CoordSPX dest);

	protected:

		EdgemapFigure(const Blueprint& bp);
		virtual ~EdgemapFigure();

		enum class Part
		{
			Outline,						// Points.
			Ellipse,						// Rect in the first two points, reversed if a third.
			Polyline						// Points, thickness and caps.
		};

		struct PartEntry
		{
			Part		type;
			int			firstPoint, nPoints;
			spx			thickness;
			LineCaps	caps;
			bool		bReversed;
		};

		struct Shape
		{
			Color		color;
			bool		bEvenOdd;
			int			firstPart, nParts;
		};

		void						_addOutlines(Axis axis);

		Axis						m_axis;						// Undefined if we are to choose.
		spx							m_tolerance;

		std::vector<Shape>			m_shapes;
		std::vector<PartEntry>		m_parts;
		std::vector<CoordSPX>		m_points;
		bool						m_bOpenShape = false;
		bool						m_bDirty = true;

		Edgemap_p					m_pEdgemap;
		EdgemapFactory_p	m_pFactory;
		CoordSPX					m_offset;

		EdgemapOutline*			m_pOutline = nullptr;		// Kept between calls for their buffers.
		PolylineOutliner*			m_pOutliner = nullptr;
		std::vector<int64_t>		m_outlineX;
		std::vector<int64_t>		m_outlineY;
		std::vector<uint8_t>		m_shapeColors;
		std::vector<uint8_t>		m_shapeEvenOdd;
		std::vector<Color>			m_colors;
	};
}

#endif //WAX_EDGEMAPFIGURE_DOT_H
