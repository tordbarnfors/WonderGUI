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
#ifndef	WAX_SDLGPURASTERMAPFACTORY_DOT_H
#define	WAX_SDLGPURASTERMAPFACTORY_DOT_H
#pragma once

#include <wax_rastermapfactory.h>

namespace wax
{

	class SdlGpuRastermapFactory;
	typedef	StrongPtr<SdlGpuRastermapFactory>	SdlGpuRastermapFactory_p;
	typedef	WeakPtr<SdlGpuRastermapFactory>		SdlGpuRastermapFactory_wp;

	//____ SdlGpuRastermapFactory _____________________________________________

	class SdlGpuRastermapFactory : public RastermapFactory
	{
	public:

		//.____ Creation __________________________________________

		static SdlGpuRastermapFactory_p	create() { return SdlGpuRastermapFactory_p(new SdlGpuRastermapFactory()); }

		//.____ Identification _________________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc _______________________________________________________

		Rastermap_p	createRastermap(const Rastermap::Blueprint& blueprint) override;

	protected:
		SdlGpuRastermapFactory() {}
		virtual ~SdlGpuRastermapFactory() {}
	};
}

#endif //WAX_SDLGPURASTERMAPFACTORY_DOT_H
