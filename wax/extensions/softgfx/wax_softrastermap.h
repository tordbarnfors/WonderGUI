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
#ifndef	WAX_SOFTRASTERMAP_DOT_H
#define	WAX_SOFTRASTERMAP_DOT_H
#pragma once

#include <wax_rastermap.h>
#include <wax_softtint.h>

#include <vector>

namespace wax
{

	class SoftRastermap;
	typedef	StrongPtr<SoftRastermap>	SoftRastermap_p;
	typedef	WeakPtr<SoftRastermap>	SoftRastermap_wp;

	//____ SoftRastermap ______________________________________________________
	/**
	 * @brief The rastermap of SoftBackend, LinearBackend and ReferenceBackend.
	 *
	 * Its content is that of Rastermap, in main memory. It keeps the Tints of its colors
	 * prepared for the backends, from when they are set.
	 */

	class SoftRastermap : public Rastermap
	{
		friend class SoftBackend;
		friend class LinearBackend;

	public:

		//.____ Creation __________________________________________________________

		static SoftRastermap_p	create(const Blueprint& blueprint);

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

	protected:

		SoftRastermap(const Blueprint& bp);
		virtual ~SoftRastermap() {}

		void	_colorsUpdated(int begin, int end) override;

		std::vector<SoftTint>	m_softTints;			// For each color that has a Tint, placed over the rastermap. Empty until one has.
	};
}

#endif //WAX_SOFTRASTERMAP_DOT_H
