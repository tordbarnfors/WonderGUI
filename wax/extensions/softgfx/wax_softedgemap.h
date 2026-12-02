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
#ifndef	WAX_SOFTEDGEMAP_DOT_H
#define	WAX_SOFTEDGEMAP_DOT_H
#pragma once

#include <wax_edgemap.h>
#include <wax_softtint.h>

#include <vector>

namespace wax
{

	class SoftEdgemap;
	typedef	StrongPtr<SoftEdgemap>	SoftEdgemap_p;
	typedef	WeakPtr<SoftEdgemap>	SoftEdgemap_wp;

	//____ SoftEdgemap ______________________________________________________
	/**
	 * @brief The edgemap of SoftBackend, LinearBackend and ReferenceBackend.
	 *
	 * Its content is that of Edgemap, in main memory. It keeps the Tints of its colors
	 * prepared for the backends, from when they are set.
	 */

	class SoftEdgemap : public Edgemap
	{
		friend class SoftBackend;
		friend class LinearBackend;

	public:

		//.____ Creation __________________________________________________________

		static SoftEdgemap_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

	protected:

		SoftEdgemap(const Blueprint& bp);
		virtual ~SoftEdgemap() {}

		void	_colorsUpdated(int begin, int end) override;

		std::vector<SoftTint>	m_softTints;			// For each color that has a Tint, placed over the edgemap. Empty until one has.
	};
}

#endif //WAX_SOFTEDGEMAP_DOT_H
