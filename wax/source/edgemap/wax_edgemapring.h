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
#ifndef WAX_EDGEMAPRING_DOT_H
#define WAX_EDGEMAPRING_DOT_H
#pragma once

#include <wax_edgemapshape.h>
#include <wax_device.h>

namespace wax
{
	class EdgemapRing;
	typedef	StrongPtr<EdgemapRing>	EdgemapRing_p;
	typedef	WeakPtr<EdgemapRing>	EdgemapRing_wp;

	//____ EdgemapRing ________________________________________________________
	/**
	 * @brief A ring, pie or donut chart, gauge or disc made into an edgemap.
	 *
	 * The ring is described by a RingSpec, exactly as for Device::drawRing(), and looks
	 * the same when drawn, apart from small differences along edges.
	 *
	 * The ring is one edgemap, whatever it has of slices, outline and hole. Its circles are
	 * followed by edges that are straight through a band of a row, within the tolerance of
	 * the Blueprint, see EdgemapShape, as are the ends of the lines between its slices. The
	 * edges of the rect with a back color and of a square ring are where the spec has them,
	 * also between pixels.
	 *
	 * Tints of the spec are placed in its rect and multiplied with the colors, as when it is
	 * drawn by the device, see EdgemapShape. Colors left undefined are not drawn, with or
	 * without a Tint: where the ring has none of the others the edgemap has no color.
	 *
	 * A ring can have c_maxSlices slices. Creating or updating a ring with more fails.
	 */

	class EdgemapRing : public EdgemapShape
	{
	public:

		struct Blueprint
		{
			EdgemapFactory_p	factory;								// Default edgemap factory of Base if not set.
			Finalizer_p			finalizer = nullptr;
			spx					tolerance = 4;							// The most a circle may stray from an edge of the edgemap, 1/16 pixel.
		};

		//.____ Creation __________________________________________

		static EdgemapRing_p	create( const Blueprint& blueprint, const RingSpec& spec );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Content _____________________________________________________

		bool				update( const RingSpec& spec );
		const RingSpec&		spec() const { return m_spec; }

		static constexpr int	c_maxSlices = 240;						// What a row through all of them has room for, with back, outline and hub.

	protected:

		EdgemapRing( const Blueprint& bp );
		virtual ~EdgemapRing() {}

		struct Interval						// Slice or gap between slices.
		{
			double		end;				// Turns from start.
			int			color;				// Index of color.
		};

		struct Line							// Line from the center and out, between two intervals, as a row meets it.
		{
			double		slope;				// How far it goes along x for each step down.
			int			color;				// Index of the color left of it.
		};

		struct Lines						// Those met by a row, from left to right.
		{
			std::vector<Line>	lines;
			int					lastColor = 0;		// Right of the last of them.
		};

		bool		_setSpec( const RingSpec& spec );
		void		_prepare( const RingSpec& spec );
		bool		_isSameSpec( const RingSpec& spec ) const;
		bool		_isSameEdges( const RingSpec& spec ) const;
		void		_regions( double y, std::vector<Region>& regions ) const override;
		int			_intervalAt( double turns ) const;

		EdgemapFactory_p		m_pFactory;
		spx						m_tolerance;

		RingSpec				m_spec;
		std::vector<RingSlice>	m_slices;

		// Geometry in pixels, as ReferenceBackend draws a ring.

		double		m_left = 0, m_top = 0, m_right = 0, m_bottom = 0;
		double		m_centerX = 0, m_centerY = 0;
		double		m_radius[4] = { 0, 0, 0, 0 };					// Outer edge, inside of outer outline, outside of inner outline, hole.
		bool		m_bSquare = false;
		double		m_insetLeft = 0, m_insetTop = 0, m_insetRight = 0, m_insetBottom = 0;
		bool		m_bSlices = false;								// Room for slices between the outlines.

		std::vector<Interval>	m_intervals;						// Around the ring from start.
		Lines					m_above;							// For rows above the center.
		Lines					m_below;							// For rows below it.

		std::vector<Color>		m_colors;							// Back, outline, hub and slices.
		std::vector<Tint*>		m_tints;							// The same, null for those without.

		RectI					m_area;								// Pixels the ring may have anything in.

		bool					m_bHasSpec = false;
	};

}

#endif //WAX_EDGEMAPRING_DOT_H
