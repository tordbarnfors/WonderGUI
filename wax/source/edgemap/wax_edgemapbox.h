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
#ifndef WAX_EDGEMAPBOX_DOT_H
#define WAX_EDGEMAPBOX_DOT_H
#pragma once

#include <wax_edgemapshape.h>
#include <wax_device.h>

namespace wax
{
	class EdgemapBox;
	typedef	StrongPtr<EdgemapBox>	EdgemapBox_p;
	typedef	WeakPtr<EdgemapBox>		EdgemapBox_wp;

	//____ EdgemapBox _________________________________________________________
	/**
	 * @brief A box with rounded corners and an outline made into an edgemap.
	 *
	 * The box is described by a RoundedBoxSpec, exactly as for Device::drawRoundedBox(),
	 * and looks the same when drawn, apart from small differences along the corners.
	 *
	 * The box is one edgemap, with or without an outline. Its corners are followed by edges
	 * that are straight through a band of a row, within the tolerance of the Blueprint, see
	 * EdgemapShape. Its straight edges are where the spec has them, also between pixels.
	 *
	 * Tints of the spec are placed in its rect and multiplied with the colors, as when it is
	 * drawn by the device, see EdgemapShape. Colors left undefined are not drawn, with or
	 * without a Tint: where the box has none of the others the edgemap has no color.
	 */

	class EdgemapBox : public EdgemapShape
	{
	public:

		struct Blueprint
		{
			EdgemapFactory_p	factory;								// Default edgemap factory of Base if not set.
			Finalizer_p			finalizer = nullptr;
			spx					tolerance = 4;							// The most a corner may stray from an edge of the edgemap, 1/16 pixel.
		};

		//.____ Creation __________________________________________

		static EdgemapBox_p	create( const Blueprint& blueprint, const RoundedBoxSpec& spec );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Content _____________________________________________________

		bool					update( const RoundedBoxSpec& spec );
		const RoundedBoxSpec&	spec() const { return m_spec; }

	protected:

		EdgemapBox( const Blueprint& bp );
		virtual ~EdgemapBox() {}

		struct Box							// A box with circular corners, in pixels.
		{
			double	left = 0, top = 0, right = 0, bottom = 0;
			double	radius[4] = { 0, 0, 0, 0 };				// Top-left, top-right, bottom-right and bottom-left.

			double	centerX(int corner) const { return (corner == 0 || corner == 3) ? left + radius[corner] : right - radius[corner]; }
			double	centerY(int corner) const { return (corner == 0 || corner == 1) ? top + radius[corner] : bottom - radius[corner]; }

			void	span( double y, double& left, double& right ) const;	// Where a row at y is inside, for rows from top to bottom.
		};

		bool		_setSpec( const RoundedBoxSpec& spec );
		void		_regions( double y, std::vector<Region>& regions ) const override;
		bool		_isSameSpec( const RoundedBoxSpec& spec ) const;
		bool		_isSameGeometry( const RoundedBoxSpec& spec ) const;

		EdgemapFactory_p	m_pFactory;
		spx					m_tolerance;
		RoundedBoxSpec		m_spec;

		Box					m_outer;
		Box					m_inner;							// Inner edge of the outline.
		bool				m_bOutline = false;					// Has an outline, otherwise m_inner isn't used.
		bool				m_bInside = false;					// Has something inside its outline.
		double				m_areaLeft = 0;

		bool				m_bHasSpec = false;
	};

}

#endif //WAX_EDGEMAPBOX_DOT_H
