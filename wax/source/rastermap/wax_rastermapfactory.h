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
#ifndef	WAX_RASTERMAPFACTORY_DOT_H
#define	WAX_RASTERMAPFACTORY_DOT_H
#pragma once

#include <wax_rastermap.h>

namespace wax
{

	class RastermapFactory;
	typedef	StrongPtr<RastermapFactory>	RastermapFactory_p;
	typedef	WeakPtr<RastermapFactory>	RastermapFactory_wp;

	//____ RastermapFactory ___________________________________________________
	/**
	 * @brief Factory class for creating rastermaps.
	 *
	 * RastermapFactory is the base class of the rastermap factories. A backend draws the
	 * rastermaps made by its own factory, see Backend::rastermapFactory(), as it does
	 * surfaces and edgemaps. What makes rastermaps as part of what it does, such as
	 * RastermapPolyline and RastermapFigure, is given a factory to make them with.
	 */

	class RastermapFactory : public Object
	{
	public:

		//.____ Identification _________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		virtual Rastermap_p	createRastermap(const Rastermap::Blueprint& blueprint) = 0;

	protected:
		RastermapFactory() {}
		virtual ~RastermapFactory() {}
	};
}

#endif //WAX_RASTERMAPFACTORY_DOT_H
