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
#ifndef WAX_EDGEMAPSHAPE_DOT_H
#define WAX_EDGEMAPSHAPE_DOT_H
#pragma once

#include <vector>
#include <functional>

#include <wax_object.h>
#include <wax_edgemap.h>
#include <wax_edgemapfactory.h>
#include <wax_tint.h>
#include <wax_types.h>
#include <wax_geo.h>

namespace wax
{
	class Device;

	class EdgemapShape;
	typedef	StrongPtr<EdgemapShape>	EdgemapShape_p;
	typedef	WeakPtr<EdgemapShape>	EdgemapShape_wp;

	//____ EdgemapShape _____________________________________________________
	/**
	 * @brief Base class for shapes made into an edgemap.
	 *
	 * The shape is made into an edgemap when generated, so drawing it is just drawing an
	 * edgemap.
	 *
	 * Changes to the shape reach its edgemap only when generate() is called, which draw() does
	 * first. Call generate() yourself to choose when the work is done, or before looking at
	 * edgemap(), offset() or bounds(), which are as of the last generate(). Draws are rendered
	 * when the canvas update ends and read the edgemap then, so an edgemap that is held
	 * elsewhere, such as by a draw that isn't rendered yet, is never changed. A new one is made
	 * in its place instead, so a shape can be drawn several times with different settings within
	 * the same canvas update.
	 *
	 * The edgemap covers the pixels the shape may have anything in, and offset() tells where
	 * its top-left corner is. Positions are given in spx, but an edgemap is drawn at whole
	 * pixels, so offset() is whole pixels and the offset given to draw() is rounded.
	 *
	 * The edges of the edgemap are straight through a band of a row. A row is one band where
	 * that is enough. It is divided into more where the shape has a level edge or the top or
	 * bottom of a circle inside the row, and where an edge would stray more than the tolerance
	 * of the shape from a straight one, as a curve does and an edge that turns.
	 *
	 * A color of the shape can have a Tint, which it is multiplied by. The edgemap gets a Tint
	 * of its own for it, made from that of the shape: with its colors multiplied by the color,
	 * and moved so that it lies where it was placed although the edgemap covers whole pixels.
	 *
	 * Subclasses describe the shape, see below.
	 */

	class EdgemapShape : public Object
	{
	public:

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Geometry ____________________________________________________

		RectSPX		bounds() const;									// As of the last generate().

		//.____ Content _____________________________________________________

		Edgemap_p	edgemap() const { return m_pEdgemap; }			// As of the last generate(), null if there is nothing to draw.
		CoordSPX	offset() const { return m_offset; }				// Of its top-left corner, whole pixels.

		virtual void	generate();									// Makes changes since the last generate() into the edgemap, see above.

		//.____ Rendering ___________________________________________________

		void		draw( Device * pDevice, CoordSPX offset = { 0,0 } );	// Calls generate() first.

	protected:
		EdgemapShape() {}
		virtual ~EdgemapShape() {}

		static EdgemapFactory_p	_factoryOrDefault( EdgemapFactory * pFactory );

		//.____ What a subclass tells of its shape __________________________
		//
		// A shape is the regions met along any row through it: _regions() gives them for the
		// row at height y, in pixels of the canvas, from the left side of the area of the
		// shape to its right side. A region is what is between two edges of the shape, with a
		// color or none.
		//
		// From one row to the next the regions are to be the same ones, in the same order,
		// each a little wider or narrower, which is what lets an edge be drawn from where a
		// region ends in one row to where it ends in the other. A region that isn't met by a
		// row is therefore given all the same, without width. The heights where that can't be
		// kept, since regions begin or end or an edge is level, are the events of the shape,
		// given to _setShape(). _regions() is asked for rows a little above and below an
		// event, and for the middle of the 64th of a row that an event between two 64ths is in.
		//
		// Edges that curve are followed within the tolerance, by what the middle of a band
		// tells. An edge that turns sharply needs more: where it does so at a height that is
		// the same for the whole shape, such as the top of a circle, that height is given as
		// an event. Where it does so here and there, such as where a line meets a circle, the
		// regions tell by counting the turns.

		struct Region
		{
			int			color;			// Index of its color, -1 if nothing is drawn.
			int			turns;			// A number that is one higher or lower for each sharp turn its end has made, from one row to another.
			double		end;			// Where it ends, in pixels from the left side of the area.
		};

		// The vector comes as an earlier call left it, and is to be set to the regions of the row,
		// none if the row is above or below the shape.

		virtual void	_regions( double y, std::vector<Region>& regions ) const = 0;

		// To be called when the shape has changed. area is the pixels it may have anything in,
		// pEvents the heights of its events in any order. pTints, if not null, has a Tint or
		// null for each color: the color is multiplied by it, placed in tintRect, which is in
		// spx of the canvas as the shape is. bSameEdges tells that only colors and tints have
		// changed since the last call, and that each color is drawn or not as it was: then
		// they are all that is set. tolerance is the most a curve may stray from an edge,
		// in spx.

		void		_setShape( const RectI& area, const Color * pColors, Tint * const * pTints, int nColors, const RectSPX& tintRect,
							   const double * pEvents, int nEvents, EdgemapFactory * pFactory, spx tolerance, bool bSameEdges );

		// Makes what was set into the edgemap, if anything was. False if that could not be done.

		bool		_write();

		Edgemap_p			m_pEdgemap;
		CoordSPX			m_offset;

	private:

		using Regions = std::vector<Region>;

		void		_writeRows( const uint8_t * pIndexes );
		void		_writeBand( double rowY, int begin, int end, const Regions& top, const Regions& bottom, int depth, bool bEventAbove, bool bEventBelow );
		void		_addBand( int height, const Regions& top, const Regions& bottom );
		void		_endRow();
		Regions&	_scratch( int index );
		void		_regionsAt( double y, Regions& regions ) const;

		RectI				m_area;
		std::vector<Color>	m_colors;
		std::vector<Tint_p>	m_tints;					// For each color, null if it has none. Kept, so that those of a spec stay.
		RectSPX				m_tintRect;
		std::vector<double>	m_events;					// In order.
		EdgemapFactory_p	m_pFactory;
		double				m_tolerance = 4 / 64.0;		// Pixels.
		bool				m_bChanged = false;			// Something to write.
		bool				m_bEdgesChanged = false;	// More than colors.

		// While writing.

		struct BandEdge { spx top, bottom; int color; };
		struct Band { int height, firstEdge, nEdges; };
		struct Break { int begin, end; };				// 64ths of a row that an event is in, or between if begin and end are the same.

		const uint8_t *			m_pIndexes = nullptr;	// Color of the edgemap for each color of the shape, 0 for none.
		std::vector<Band>		m_rowBands;
		std::vector<BandEdge>	m_rowEdges;
		std::vector<Break>		m_breaks;
		std::vector<Regions>	m_scratchRegions;
		bool					m_bAnythingWritten = false;
	};

} // namespace wax
#endif //WAX_EDGEMAPSHAPE_DOT_H
