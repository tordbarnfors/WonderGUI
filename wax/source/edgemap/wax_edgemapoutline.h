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
#ifndef	WAX_EDGEMAPOUTLINE_DOT_H
#define	WAX_EDGEMAPOUTLINE_DOT_H
#pragma once

#include <wax_edgemap.h>
#include <wax_device.h>

#include <vector>

namespace wax
{

	//____ EdgemapOutline ___________________________________________________
	/**
	 * @brief Shapes as outlines, written into an Edgemap. For generators of edgemaps.
	 *
	 * Each shape is one or more closed outlines, polygons with their points in spx, and is
	 * what is inside them: where the outlines around a point don't add up to zero, counted 1
	 * for those going one way around it and -1 for the other, or where there is an odd
	 * number of them, if the shape is even-odd. Outlines may cross themselves and each other.
	 *
	 * Shapes are in order, each on top of those before it, and have a color each, which
	 * several can share. A point has the color of the topmost shape it is inside. So what is
	 * written has no shape left in it, only where one color gives way to another.
	 *
	 * Outlines are kept as chains: the parts of them going steadily down or up the canvas,
	 * each an edge with its vertices in order down the canvas. Splits are where chains begin
	 * and end and where two of them cross, so between two splits the same chains are there in
	 * the same order. A row gets a band for each part of it between two splits, and more where
	 * a chain has a vertex further than a tolerance from the straight edge of the band.
	 *
	 * Everything is integer math.
	 */

	class EdgemapOutline
	{
	public:

		// Shapes are numbered from 0 in the order they are to cover each other. All outlines
		// of all shapes are added before prepare().

		// Shapes go into an edgemap with the given axis, see Edgemap. All positions here are as
		// seen all the same.

		void	clear(Axis axis = Axis::X);

		// The axis that is likely to give the smaller edgemap of what has been added, going by how
		// many edges its rows would cross and how often they would be broken. The axis it was
		// cleared for is kept unless the other is clearly better, so that it doesn't change back
		// and forth for outlines that are about as good either way.

		Axis	preferredAxis() const;
		void	addContour(const int64_t* pX, const int64_t* pY, int nPoints, int shape);

		// An ellipse as an outline, flattened to within sagitta spx. Going the other way
		// around if bReversed, which makes it a hole in an outline around it.

		void	addEllipse(int64_t centerX, int64_t centerY, int64_t radiusX, int64_t radiusY, int sagitta, bool bReversed, int shape);

		// Makes ready for bounds() and write(). Returns false if there is nothing.

		bool	prepare();

		const int64_t*	bounds() const { return m_bounds; }			// Left, top, right, bottom, spx.

		// Writes all rows of an edgemap, of the axis shapes were added for, whose top-left corner is at pixel left, top. A shape
		// has the color pColors gives it, as Edgemap::addEdge() takes it, and is even-odd if pEvenOdd
		// says so.

		void	write(Edgemap* pEdgemap, int64_t left, int64_t top, spx tolerance, int nShapes, const uint8_t* pColors, const uint8_t* pEvenOdd);

	protected:

		// Edge with vertices in order of increasing y.

		struct Polyline
		{
			const int64_t*	pY;
			const int64_t*	pX;
			int				n;
			int				line;			// Line last used, from vertex line to line + 1.
		};

		struct Chain
		{
			Polyline	polyline;
			int64_t		top, bottom;
			int			winding;			// 1 if the outline goes down along it, -1 if up.
			int			shape;
		};

		static inline int64_t	_polylineX(Polyline& polyline, int64_t y);

		void	_addCrossingSplits();
		void	_emitBands(Edgemap* pEdgemap, int64_t ya, int64_t yb, int nEdges, int64_t originX, spx tolerance);

		// What preferredAxis() goes by: for each axis how far outlines go across its rows, added up,
		// and how many chains they make. And from where to where
		// they go that way.

		int64_t		_axisCost(int axis) const;

		Axis		m_axis = Axis::X;
		int64_t		m_across[2] = { 0, 0 };
		int64_t		m_nAxisChains[2] = { 0, 0 };
		int64_t		m_lowest[2] = { 0, 0 };
		int64_t		m_highest[2] = { 0, 0 };

		std::vector<int64_t>	m_chainX;
		std::vector<int64_t>	m_chainY;
		std::vector<Chain>		m_chains;			// In order of top once prepared.
		std::vector<int64_t>	m_chainSplits;
		std::vector<int>		m_activeChains;
		std::vector<int64_t>	m_activeKeys;
		int64_t					m_bounds[4] = { 0, 0, 0, 0 };

		std::vector<int>		m_bandChains;		// Chains that are the edges of a band...
		std::vector<int>		m_bandColors;		// ...and the color right of each.
		std::vector<int64_t>	m_bandTop;
		std::vector<int64_t>	m_bandBottom;

		std::vector<int>		m_windings;			// Of each shape, while going along a row.
		std::vector<uint8_t>	m_inside;
		std::vector<int>		m_touched;			// Shapes with a winding that isn't 0.

		std::vector<int64_t>	m_ellipseX;
		std::vector<int64_t>	m_ellipseY;
	};

	//____ PolylineOutliner ___________________________________________________
	/**
	 * @brief Makes the outline of a polyline, for EdgemapOutline.
	 *
	 * The outline is the cap of the first end, one side of the segments up to the cap of the
	 * last end, and the other side back again. Positions are a along a segment and w across
	 * it, to the left of its direction as seen on the canvas (y pointing down), in 1/16 spx,
	 * with the side at w = r called 1 and the one at w = -r called -1.
	 *
	 * At a joint the polyline turns towards one of the sides, its inside. There the sides of
	 * the two segments meet, r * tan(angle / 2) before and after the joint, the angle being
	 * how much the polyline turns. On the other side they are r apart and the outline follows
	 * the round join between them, an arc flattened as round caps are. A joint where the
	 * polyline goes straight on adds nothing to the outline.
	 *
	 * When a segment is too short for its side to reach the points where it meets the sides
	 * of its neighbors, or the polyline turns straight back, the outline goes from the side of
	 * one segment to the point of the joint and on to the side of the next instead. It crosses
	 * itself then, but has the same inside, counted by winding number.
	 *
	 * An end whose cut reaches beyond the other end of its segment, as a Vertical end on a
	 * steep and short one can, is cut off there.
	 *
	 * Caps and arcs are flattened as SoftShapes flattens those of lines, to within 1 spx, and
	 * vertices are rounded to whole spx.
	 */

	class PolylineOutliner
	{
	public:

		// Makes the outline of a polyline through nPoints points, none the same as the one
		// before it. Returns false if there is nothing to draw.

		bool	make(int nPoints, const CoordSPX* pPoints, spx thickness, LineCaps caps);

		const int64_t*	x() const { return m_outlineX.data(); }
		const int64_t*	y() const { return m_outlineY.data(); }
		int				nbPoints() const { return int(m_outlineX.size()); }

	protected:

		static constexpr int		c_maxSagitta = 1;						// Most a chord may stray from its circle, spx.
		static constexpr int		c_lineUnitShift = 4;					// Lines are worked out in 1/16 spx.
		static constexpr int64_t	c_maxCapReach = int64_t(1) << 26;		// 65536 pixels in 1/16 spx.
		static constexpr int		c_maxLineThickness = 65535;				// spx.

		struct ProfilePoint
		{
			int32_t		w;					// Across the line.
			int32_t		a;					// Along the line, where the line begins at w.
		};

		void	_capProfile(LineCap cap, int32_t r, int32_t dirX, int32_t dirY, std::vector<ProfilePoint>& profile);
		void	_roundJoinArc(int32_t r);
		void	_addOutlinePoint(int64_t x, int64_t y);
		void	_addJoin(int64_t x, int64_t y, const int32_t* pDirA, const int32_t* pDirB, int32_t r, int side, bool bReversed, bool bArc, int32_t inset, bool bInsetOK);

		std::vector<ProfilePoint>	m_profiles[2];
		std::vector<ProfilePoint>	m_arc;				// Half circle of a round join, as a round cap.
		std::vector<int32_t>		m_arcCos;			// Cosine of the angle of each of its points, 2.30.
		std::vector<int32_t>		m_segmentDirs;		// Of each segment: direction scaled, then of length 1 (2.30).
		std::vector<int64_t>		m_segmentLengths;	// 1/16 spx.
		std::vector<int64_t>		m_joinInsets;		// How far from each joint the sides meet on its inside, 1/16 spx.
		std::vector<int8_t>			m_joinSides;		// Side that is the inside of each joint, 0 if straight.
		std::vector<int64_t>		m_outlineX;
		std::vector<int64_t>		m_outlineY;
		std::vector<int64_t>		m_joinX;
		std::vector<int64_t>		m_joinY;
	};
}

#endif //WAX_EDGEMAPOUTLINE_DOT_H
